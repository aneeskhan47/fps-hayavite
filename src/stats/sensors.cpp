#include "stats/sensors.h"

#include "app/app.h"
#include "stats/lhwm_scan.h"
#include "lhwm-cpp-wrapper.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>

#include "app/window.h"  // NowMs

GpuInfo g_gpuList[MAX_GPUS];
int g_gpuCount = 0;

float g_gpuUsage = 0.0f;
float g_gpuTemp  = 0.0f;
float g_vramUsed  = 0.0f;  // in GB
float g_vramTotal = 0.0f;  // in GB

float g_cpuTemp = 0.0f;
bool  g_cpuTempAvailable = false;

bool  g_lhwmAvailable = false;
std::string g_lhwmCpuTempPath;      // e.g., "/amdcpu/0/temperature/3"
std::string g_lhwmGpuTempPath;      // e.g., "/gpu-nvidia/0/temperature/0"
std::string g_lhwmGpuLoadPath;      // e.g., "/gpu-nvidia/0/load/0"
std::string g_lhwmGpuVramUsedPath;  // VRAM used
std::string g_lhwmGpuVramTotalPath; // VRAM total
std::string g_lhwmCpuPowerPath;     // CPU package power sensor
std::string g_lhwmGpuPowerPath;     // Active GPU power sensor
std::string g_lhwmCpuFanPath;       // CPU fan sensor (from any hardware node)
std::string g_lhwmGpuFanPath;       // Active GPU fan sensor
float g_lhwmCpuTemp = 0.0f;         // CPU temp from LHWM (used directly)
float g_cpuPower = 0.0f;            // CPU power draw in Watts
float g_gpuPower = 0.0f;            // GPU power draw in Watts
float g_cpuFanRpm = 0.0f;           // CPU fan speed in RPM
float g_gpuFanRpm = 0.0f;           // GPU fan speed in RPM

std::vector<std::pair<std::string, std::string>> g_cpuClockOpts;
float g_cpuClockMHz = 0.f;
float g_gpuCoreClockMHz = 0.f;
float g_cpuSpark[FREQ_SPARK_LEN];
int   g_cpuSparkN = 0;
float g_gpuSpark[FREQ_SPARK_LEN];
int   g_gpuSparkN = 0;
std::atomic<bool> g_lhwmInitFinished{false};

static const char* kNativeGpuClockPath = "native:gpu-core";
gpu::Sample g_gpuNative;  // latest native readings for the selected GPU (refreshed each frame)
std::vector<OtherGpuStats> g_otherGpus;

bool SelectedGpuIsNative()
{
    const int i = g_Config.selectedGpu;
    return i >= 0 && i < g_gpuCount && g_gpuList[i].nativeIndex >= 0;
}

// Any GPU stats at all for the selected GPU (native or LHWM).
bool GpuStatsAvailable()
{
    return g_gpuCount > 0 && (SelectedGpuIsNative() || g_lhwmAvailable);
}

bool GpuPowerAvailable()
{
    return g_gpuCount > 0 && (g_gpuNative.powerW >= 0.f || (g_lhwmAvailable && !g_lhwmGpuPowerPath.empty()));
}

bool GpuFanAvailable()
{
    return g_gpuCount > 0 && (g_gpuNative.fanRpm >= 0.f || (g_lhwmAvailable && !g_lhwmGpuFanPath.empty()));
}

bool GpuClockAvailable()
{
    const char* p = g_Config.gpuCoreFreqPath;
    if (!p[0] || g_gpuCount == 0) return false;
    if (IsNativeClockPath(p))
        return SelectedGpuIsNative() && gpu::Adapters()[g_gpuList[g_Config.selectedGpu].nativeIndex].hasClock;
    return g_lhwmAvailable;
}

void ValidateFrequencyPaths()
{
    // Saved LHWM sensor paths cannot be checked until the LHWM scan is applied.
    if (!g_lhwmInitFinished.load(std::memory_order_acquire)) return;
    if (!FreqPathValid(g_Config.cpuFreqPath, g_cpuClockOpts))
        g_Config.cpuFreqPath[0] = '\0';
    if (g_gpuCount > 0 && g_Config.selectedGpu >= 0 && g_Config.selectedGpu < g_gpuCount) {
        GpuInfo& g = g_gpuList[g_Config.selectedGpu];
        if (!FreqPathValid(g_Config.gpuCoreFreqPath, g.coreClockOpts))
            g_Config.gpuCoreFreqPath[0] = '\0';
    } else {
        g_Config.gpuCoreFreqPath[0] = '\0';
    }
}

// All LibreHardwareMonitor reads go through here. Each one makes LHWM refresh the whole device
// behind the sensor (driver calls that wake CPU cores), so a sensor is read at most once per
// lhwmIntervalSec and the last value is returned in between. Main thread only; may throw.
static float ReadLhwm(const std::string& path)
{
    struct Cached { float value; double at; };
    static std::map<std::string, Cached> cache;
    const double now = NowMs();
    const auto it = cache.find(path);
    if (it != cache.end() && now - it->second.at < g_Config.lhwmIntervalSec * 1000.0 - 50.0)
        return it->second.value;
    const float v = LHWM::GetSensorValue(path);
    cache[path] = { v, now };
    return v;
}

void PollClockSensors()
{
    try {
        if (g_lhwmAvailable && (g_Config.showCpuFreq || g_Config.TrayWants(TRAY_CPU_CLOCK)) && g_Config.cpuFreqPath[0])
            g_cpuClockMHz = ReadLhwm(g_Config.cpuFreqPath);
        else
            g_cpuClockMHz = 0.f;

        if ((g_Config.showGpuCoreFreq || g_Config.TrayWants(TRAY_GPU_CLOCK)) && GpuClockAvailable()) {
            if (IsNativeClockPath(g_Config.gpuCoreFreqPath)) {
                const float mhz = gpu::GetSample().coreClockMHz;  // sampled off-thread
                g_gpuCoreClockMHz = mhz > 0.f ? mhz : 0.f;
            } else {
                g_gpuCoreClockMHz = ReadLhwm(g_Config.gpuCoreFreqPath);
            }
        } else {
            g_gpuCoreClockMHz = 0.f;
        }

        SparkPush(g_cpuSpark, g_cpuSparkN, FREQ_SPARK_LEN, g_cpuClockMHz > 0.f ? g_cpuClockMHz : 0.f);
        SparkPush(g_gpuSpark, g_gpuSparkN, FREQ_SPARK_LEN, g_gpuCoreClockMHz > 0.f ? g_gpuCoreClockMHz : 0.f);
    } catch (...) {
    }
}

// CPU sensors that only LibreHardwareMonitor provides (temperature, package power, fan). Every
// read makes LHWM refresh the hardware behind it, so only the ones on screen are read.
void PollLHWMStats()
{
    if (!g_lhwmAvailable) return;

    try {
        // CPU temperature (stored in g_lhwmCpuTemp, used directly elsewhere)
        if (!g_lhwmCpuTempPath.empty() && (g_Config.showCpuTemp || g_Config.TrayWants(TRAY_CPU_TEMP))) {
            g_lhwmCpuTemp = ReadLhwm(g_lhwmCpuTempPath);
        }
        if (!g_lhwmCpuPowerPath.empty() && (g_Config.showCpuPower || g_Config.TrayWants(TRAY_CPU_POWER))) {
            g_cpuPower = ReadLhwm(g_lhwmCpuPowerPath);
        }
        if (!g_lhwmCpuFanPath.empty() && (g_Config.showCpuFan || g_Config.TrayWants(TRAY_CPU_FAN))) {
            g_cpuFanRpm = ReadLhwm(g_lhwmCpuFanPath);
        }
    }
    catch (...) {
        // Silently ignore polling errors
    }
}

static float LhwmReadOr(const std::string& path, float fallback, bool wanted = true)
{
    if (!wanted || !g_lhwmAvailable || path.empty()) return fallback;
    try {
        return ReadLhwm(path);
    } catch (...) {
        return fallback;
    }
}

// GPU stats for the selected GPU: native readings first (gpu_native), LHWM sensors only
// for what the native sources cannot provide on this GPU / driver.
void PollGpuStats()
{
    const gpu::Sample& s = g_gpuNative;
    g_gpuUsage  = s.usagePct    >= 0.f ? s.usagePct    : LhwmReadOr(g_lhwmGpuLoadPath, g_gpuUsage);
    g_gpuTemp   = s.tempC       >= 0.f ? s.tempC       : LhwmReadOr(g_lhwmGpuTempPath, g_gpuTemp);
    // LHWM reports VRAM in MB; the overlay shows GB
    g_vramUsed  = s.vramUsedGB  >= 0.f ? s.vramUsedGB  : LhwmReadOr(g_lhwmGpuVramUsedPath, g_vramUsed * 1024.0f) / 1024.0f;
    g_vramTotal = s.vramTotalGB >= 0.f ? s.vramTotalGB : LhwmReadOr(g_lhwmGpuVramTotalPath, g_vramTotal * 1024.0f) / 1024.0f;
    g_gpuPower  = s.powerW      >= 0.f ? s.powerW      : LhwmReadOr(g_lhwmGpuPowerPath, g_gpuPower,
                                                            g_Config.showGpuPower || g_Config.TrayWants(TRAY_GPU_POWER));
    g_gpuFanRpm = s.fanRpm      >= 0.f ? s.fanRpm      : LhwmReadOr(g_lhwmGpuFanPath, g_gpuFanRpm,
                                                            g_Config.showGpuFan || g_Config.TrayWants(TRAY_GPU_FAN));
}

// The other GPUs ticked on the GPU page (never the selected one): native readings where the
// adapter has them, LHWM sensors for the rest.
void PollOtherGpus()
{
    std::vector<int> listIdx;
    std::vector<int> nativeIdx;
    for (int i = 0; i < g_gpuCount; i++) {
        if (i == g_Config.selectedGpu || !NameListContains(g_Config.extraGpus, g_gpuList[i].name)) continue;
        listIdx.push_back(i);
        if (g_gpuList[i].nativeIndex >= 0) nativeIdx.push_back(g_gpuList[i].nativeIndex);
    }
    gpu::SetExtraAdapters(nativeIdx);

    std::vector<OtherGpuStats> out;
    for (int i : listIdx) {
        const GpuInfo& g = g_gpuList[i];
        const gpu::Sample s = g.nativeIndex >= 0 ? gpu::GetAdapterSample(g.nativeIndex) : gpu::Sample{};
        OtherGpuStats o;
        o.name  = g.name;
        o.usage = s.usagePct >= 0.f ? s.usagePct : LhwmReadOr(g.loadPath, -1.f);
        o.tempC = s.tempC    >= 0.f ? s.tempC    : LhwmReadOr(g.tempPath, -1.f);
        const float usedMb  = LhwmReadOr(g.vramUsedPath, -1.f);
        const float totalMb = LhwmReadOr(g.vramTotalPath, -1.f);
        o.vramUsedGB  = s.vramUsedGB  >= 0.f ? s.vramUsedGB  : (usedMb  >= 0.f ? usedMb  / 1024.f : -1.f);
        o.vramTotalGB = s.vramTotalGB >= 0.f ? s.vramTotalGB : (totalMb >= 0.f ? totalMb / 1024.f : -1.f);
        out.push_back(o);
    }
    g_otherGpus.swap(out);
}

MetricState GpuMetricState(bool nativeHas, bool lhwmHas)
{
    return EvaluateMetricState(g_gpuCount > 0, nativeHas, g_lhwmInitFinished.load(std::memory_order_acquire),
                               g_lhwmAvailable, lhwmHas);
}

static std::vector<std::string> GpuListNames()
{
    std::vector<std::string> names;
    for (int i = 0; i < g_gpuCount; i++) names.push_back(g_gpuList[i].name);
    return names;
}

// The GPU to monitor: saved name first (stable across driver / enumeration order changes),
// else the index saved by v1.x, which pointed into LibreHardwareMonitor's name-sorted list.
static int ResolveSelectedGpu()
{
    return ResolveGpuIndex(GpuListNames(), g_Config.selectedGpuName, g_Config.selectedGpu);
}

static void ApplySelectedGpu(int index)
{
    if (index < 0 || index >= g_gpuCount) return;

    g_Config.selectedGpu = index;
    snprintf(g_Config.selectedGpuName, sizeof(g_Config.selectedGpuName), "%s", g_gpuList[index].name);

    // Update active LHWM sensor paths (used where native readings are unavailable)
    g_lhwmGpuTempPath = g_gpuList[index].tempPath;
    g_lhwmGpuLoadPath = g_gpuList[index].loadPath;
    g_lhwmGpuVramUsedPath = g_gpuList[index].vramUsedPath;
    g_lhwmGpuVramTotalPath = g_gpuList[index].vramTotalPath;
    g_lhwmGpuPowerPath = g_gpuList[index].powerPath;
    g_lhwmGpuFanPath   = g_gpuList[index].fanPath;

    snprintf(g_gpuName, sizeof(g_gpuName), "%s", g_gpuList[index].name);

    gpu::SetActiveAdapter(g_gpuList[index].nativeIndex);
    g_gpuNative = gpu::Sample{};
}

// Switch to a different GPU by index (settings UI)
void SelectGpu(int index)
{
    if (index < 0 || index >= g_gpuCount) return;
    ApplySelectedGpu(index);
    ValidateFrequencyPaths();
}

// Native GPU list from DXGI — available immediately, before LibreHardwareMonitor loads.
void InitNativeGpus()
{
    if (!gpu::Init()) return;
    const auto& adapters = gpu::Adapters();
    for (size_t i = 0; i < adapters.size() && g_gpuCount < MAX_GPUS; i++) {
        GpuInfo& g = g_gpuList[g_gpuCount];
        g = GpuInfo{};
        snprintf(g.name, sizeof(g.name), "%s", adapters[i].name.c_str());
        g.nativeIndex = (int)i;
        if (adapters[i].hasClock)
            g.coreClockOpts.push_back({ "GPU Core (native)", kNativeGpuClockPath });
        g_gpuCount++;
    }
    if (g_gpuCount > 0)
        ApplySelectedGpu(ResolveSelectedGpu());
}

// Main thread: publish the LHWM scan. LHWM GPU nodes are attached to native adapters (same
// name, else the only native adapter of the same vendor) so their sensors serve as fallbacks;
// GPUs only LHWM knows about are added as LHWM-only entries.
void ApplyLhwmScan()
{
    LhwmScan& scan = g_lhwmScan;
    if (scan.ok) {
        g_lhwmCpuTempPath  = scan.cpuTempPath;
        g_lhwmCpuPowerPath = scan.cpuPowerPath;
        g_lhwmCpuFanPath   = scan.cpuFanPath;
        g_cpuClockOpts     = scan.cpuClockOpts;

        std::vector<GpuAttachSlot> slots;
        for (int i = 0; i < g_gpuCount; i++) {
            GpuAttachSlot s;
            s.name        = g_gpuList[i].name;
            s.nativeIndex = g_gpuList[i].nativeIndex;
            s.vendorId    = s.nativeIndex >= 0 ? gpu::Adapters()[s.nativeIndex].vendorId : 0;
            slots.push_back(s);
        }
        for (const auto& node : scan.gpus) {
            const int target = MatchLhwmGpuNode(slots, node.info.name, node.vendorId);
            if (target < 0) {
                if (g_gpuCount >= MAX_GPUS) continue;
                g_gpuList[g_gpuCount] = node.info;
                g_gpuList[g_gpuCount].nativeIndex = -1;
                g_gpuCount++;
                GpuAttachSlot s;
                s.name    = node.info.name;
                s.claimed = true;
                slots.push_back(s);
                continue;
            }
            slots[target].claimed = true;
            GpuInfo& g = g_gpuList[target];
            g.tempPath      = node.info.tempPath;
            g.loadPath      = node.info.loadPath;
            g.loadPathPri   = node.info.loadPathPri;
            g.vramUsedPath  = node.info.vramUsedPath;
            g.vramTotalPath = node.info.vramTotalPath;
            g.vramTotalPri  = node.info.vramTotalPri;
            g.powerPath     = node.info.powerPath;
            g.fanPath       = node.info.fanPath;
            for (const auto& opt : node.info.coreClockOpts)
                g.coreClockOpts.push_back(opt);
        }
    }
    g_lhwmAvailable = scan.ok;
    g_lhwmInitFinished.store(true, std::memory_order_release);

    if (g_gpuCount > 0)
        ApplySelectedGpu(ResolveSelectedGpu());
    ValidateFrequencyPaths();
}
