// AMD GPU telemetry through ADLX (amdadlx64.dll, installed with the Adrenalin driver).
// ADLX covers RDNA (RX 5000) and newer, plus recent Ryzen APUs; on older cards (Polaris,
// Vega) the driver either has no ADLX or reports the metrics as unsupported, and the
// readings stay negative so LibreHardwareMonitor (which uses AMD's older ADL) fills in.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "gpu/gpu_vendor.h"

#include <windows.h>

#include <mutex>
#include <vector>

#include "ADLX.h"
#include "IPerformanceMonitoring.h"
#include "ISystem2.h"

namespace gpu {
namespace adlx {
namespace {

using namespace ::adlx;

struct Device {
    IADLXGPU* gpu = nullptr;
    bool usage = false, temp = false, hotspot = false, power = false, boardPower = false;
    bool fan = false, vram = false, clock = false;
    float totalGB = -1.f;
};

HMODULE                              g_dll  = nullptr;
ADLXTerminate_Fn                     g_term = nullptr;
IADLXSystem*                         g_sys  = nullptr;
IADLXPerformanceMonitoringServices*  g_perf = nullptr;
std::vector<Device*>                 g_devices;   // every AMD GPU ADLX reported
std::vector<bool>                    g_claimed;
std::mutex                           g_mutex;     // ADLX metrics calls (sampler thread) vs Unload

bool Supported(IADLXGPUMetricsSupport* s, ADLX_RESULT (ADLX_STD_CALL IADLXGPUMetricsSupport::*fn)(adlx_bool*))
{
    adlx_bool b = false;
    return s && ADLX_SUCCEEDED((s->*fn)(&b)) && b;
}

bool InitSystem()
{
    // ADLXInitialize2 on current drivers, ADLXInitialize on older ones; the "incompatible
    // driver" variants let an older driver run the basic interfaces used here.
    auto init2   = (ADLXInitialize2_Fn)GetProcAddress(g_dll, ADLX_INIT2_FUNCTION_NAME);
    auto init2Ex = (ADLXInitialize2_Fn)GetProcAddress(g_dll, ADLX_INIT2_WITH_INCOMPATIBLE_DRIVER_FUNCTION_NAME);
    auto init    = (ADLXInitialize_Fn)GetProcAddress(g_dll, ADLX_INIT_FUNCTION_NAME);
    auto initEx  = (ADLXInitialize_Fn)GetProcAddress(g_dll, ADLX_INIT_WITH_INCOMPATIBLE_DRIVER_FUNCTION_NAME);
    IADLMapping* mapping = nullptr;
    if (init2   && ADLX_SUCCEEDED(init2(ADLX_FULL_VERSION, &g_sys, &mapping)) && g_sys) return true;
    if (init2Ex && ADLX_SUCCEEDED(init2Ex(ADLX_FULL_VERSION, &g_sys, &mapping)) && g_sys) return true;
    if (init    && ADLX_SUCCEEDED(init(ADLX_FULL_VERSION, &g_sys)) && g_sys) return true;
    if (initEx  && ADLX_SUCCEEDED(initEx(ADLX_FULL_VERSION, &g_sys)) && g_sys) return true;
    g_sys = nullptr;
    return false;
}

void AddDevice(IADLXGPU* gpu)
{
    Device* d = new Device;
    d->gpu = gpu;
    adlx_uint mb = 0;
    if (ADLX_SUCCEEDED(gpu->TotalVRAM(&mb)) && mb > 0) d->totalGB = (float)mb / 1024.f;
    IADLXGPUMetricsSupport* s = nullptr;
    if (ADLX_SUCCEEDED(g_perf->GetSupportedGPUMetrics(gpu, &s)) && s) {
        d->usage      = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUUsage);
        d->temp       = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUTemperature);
        d->hotspot    = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUHotspotTemperature);
        d->power      = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUPower);
        d->boardPower = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUTotalBoardPower);
        d->fan        = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUFanSpeed);
        d->vram       = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUVRAM);
        d->clock      = Supported(s, &IADLXGPUMetricsSupport::IsSupportedGPUClockSpeed);
        s->Release();
    }
    g_devices.push_back(d);
}

bool Luid(IADLXGPU* gpu, ADLX_LUID& out)
{
    IADLXGPU2* g2 = nullptr;  // LUID needs a driver with IADLXGPU2
    if (gpu->QueryInterface(IADLXGPU2::IID(), (void**)&g2) != ADLX_OK || !g2) return false;
    const bool ok = ADLX_SUCCEEDED(g2->LUID(&out));
    g2->Release();
    return ok;
}

} // namespace

bool Load()
{
    if (g_sys) return true;
    g_dll = LoadLibraryExW(L"amdadlx64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g_dll) return false;
    g_term = (ADLXTerminate_Fn)GetProcAddress(g_dll, ADLX_TERMINATE_FUNCTION_NAME);
    if (!g_term || !InitSystem() || ADLX_FAILED(g_sys->GetPerformanceMonitoringServices(&g_perf)) || !g_perf) {
        Unload();
        return false;
    }
    IADLXGPUList* list = nullptr;
    if (ADLX_SUCCEEDED(g_sys->GetGPUs(&list)) && list) {
        for (adlx_uint i = list->Begin(); i != list->End(); i++) {
            IADLXGPU* gpu = nullptr;
            if (ADLX_SUCCEEDED(list->At(i, &gpu)) && gpu) AddDevice(gpu);
        }
        list->Release();
    }
    g_claimed.assign(g_devices.size(), false);
    if (g_devices.empty()) { Unload(); return false; }
    return true;
}

void Unload()
{
    std::lock_guard<std::mutex> lk(g_mutex);
    // Every interface must be released before ADLXTerminate unloads the library.
    for (Device* d : g_devices) { if (d->gpu) d->gpu->Release(); delete d; }
    g_devices.clear();
    g_claimed.clear();
    if (g_perf) { g_perf->Release(); g_perf = nullptr; }
    if (g_sys && g_term) g_term();  // the system interface is owned by ADLX
    g_sys = nullptr;
    g_term = nullptr;
    if (g_dll) { FreeLibrary(g_dll); g_dll = nullptr; }
}

void* FindDevice(uint32_t luidLow, int32_t luidHigh, bool onlyAmdAdapter)
{
    for (size_t i = 0; i < g_devices.size(); i++) {
        ADLX_LUID l = {};
        if (!g_claimed[i] && Luid(g_devices[i]->gpu, l) && l.lowPart == luidLow && l.highPart == luidHigh) {
            g_claimed[i] = true;
            return g_devices[i];
        }
    }
    if (onlyAmdAdapter && g_devices.size() == 1 && !g_claimed[0]) {
        ADLX_LUID l = {};
        if (!Luid(g_devices[0]->gpu, l)) { g_claimed[0] = true; return g_devices[0]; }
    }
    return nullptr;
}

bool HasClock(void* dev) { return dev && static_cast<Device*>(dev)->clock; }

bool Read(void* dev, VendorReading& r)
{
    Device* d = static_cast<Device*>(dev);
    if (!d) return false;
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_perf) return false;
    r.vramTotalGB = d->totalGB;
    IADLXGPUMetrics* m = nullptr;
    if (ADLX_FAILED(g_perf->GetCurrentGPUMetrics(d->gpu, &m)) || !m) return false;
    adlx_double v = 0;
    adlx_int    n = 0;
    if (d->usage && ADLX_SUCCEEDED(m->GPUUsage(&v)) && v >= 0) r.usagePct = (float)v;
    // Edge temperature (what Adrenalin shows as "GPU Temperature"); hotspot only without it.
    if (d->temp && ADLX_SUCCEEDED(m->GPUTemperature(&v)) && v > 0) r.tempC = (float)v;
    else if (d->hotspot && ADLX_SUCCEEDED(m->GPUHotspotTemperature(&v)) && v > 0) r.tempC = (float)v;
    // "GPU Power" as in Adrenalin; total board power on cards that only report that.
    if (d->power && ADLX_SUCCEEDED(m->GPUPower(&v)) && v > 0) r.powerW = (float)v;
    else if (d->boardPower && ADLX_SUCCEEDED(m->GPUTotalBoardPower(&v)) && v > 0) r.powerW = (float)v;
    if (d->fan && ADLX_SUCCEEDED(m->GPUFanSpeed(&n)) && n >= 0) r.fanRpm = (float)n;  // 0 = fan stopped
    if (d->vram && ADLX_SUCCEEDED(m->GPUVRAM(&n)) && n >= 0) r.vramUsedGB = (float)n / 1024.f;
    if (d->clock && ADLX_SUCCEEDED(m->GPUClockSpeed(&n)) && n > 0) r.clockMHz = (float)n;
    m->Release();
    return true;
}

float ReadClockMHz(void* dev)
{
    Device* d = static_cast<Device*>(dev);
    if (!d || !d->clock) return -1.f;
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_perf) return -1.f;
    IADLXGPUMetrics* m = nullptr;
    if (ADLX_FAILED(g_perf->GetCurrentGPUMetrics(d->gpu, &m)) || !m) return -1.f;
    adlx_int n = 0;
    const float mhz = ADLX_SUCCEEDED(m->GPUClockSpeed(&n)) && n > 0 ? (float)n : -1.f;
    m->Release();
    return mhz;
}

} // namespace adlx
} // namespace gpu
