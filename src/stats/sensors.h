// Hardware readings shown on the overlay: the GPU list and selection, GPU stats (native with LHWM
// fallback), LHWM CPU sensors and the clock sparklines.
#pragma once

#include "config/config.h"
#include "core/stats_logic.h"
#include "gpu/gpu_native.h"
#include "stats/gpu_info.h"

#include <atomic>
#include <string>
#include <utility>
#include <vector>

extern GpuInfo g_gpuList[MAX_GPUS];
extern int     g_gpuCount;

// ── GPU stats for the selected GPU ──
extern float g_gpuUsage;
extern float g_gpuTemp;
extern float g_vramUsed;   // GB
extern float g_vramTotal;  // GB
extern float g_gpuPower;   // W
extern float g_gpuFanRpm;
extern gpu::Sample g_gpuNative;  // latest native readings (refreshed each frame)

// ── CPU temperature (LHWM, else WMI) ──
extern float g_cpuTemp;
extern bool  g_cpuTempAvailable;

// ── LibreHardwareMonitor state ──
extern bool  g_lhwmAvailable;
extern std::atomic<bool> g_lhwmInitFinished;  // set on the main thread once the scan is applied
extern std::string g_lhwmCpuTempPath;
extern std::string g_lhwmGpuTempPath;
extern std::string g_lhwmGpuLoadPath;
extern std::string g_lhwmGpuVramUsedPath;
extern std::string g_lhwmGpuVramTotalPath;
extern std::string g_lhwmCpuPowerPath;
extern std::string g_lhwmGpuPowerPath;
extern std::string g_lhwmCpuFanPath;
extern std::string g_lhwmGpuFanPath;
extern float g_lhwmCpuTemp;
extern float g_cpuPower;
extern float g_cpuFanRpm;

// ── Clock options, live values (MHz) and sparkline history ──
extern std::vector<std::pair<std::string, std::string>> g_cpuClockOpts;
extern float g_cpuClockMHz;
extern float g_gpuCoreClockMHz;
extern float g_cpuSpark[FREQ_SPARK_LEN];
extern int   g_cpuSparkN;
extern float g_gpuSpark[FREQ_SPARK_LEN];
extern int   g_gpuSparkN;

// Other GPUs the user chose to show as well (GPU page), refreshed by PollOtherGpus.
struct OtherGpuStats {
    const char* name = "";
    float usage = -1.f, tempC = -1.f, vramUsedGB = -1.f, vramTotalGB = -1.f;  // negative = unavailable
};
extern std::vector<OtherGpuStats> g_otherGpus;

bool SelectedGpuIsNative();
bool GpuStatsAvailable();   // any GPU stats for the selected GPU (native or LHWM)
bool GpuPowerAvailable();
bool GpuFanAvailable();
bool GpuClockAvailable();
MetricState GpuMetricState(bool nativeHas, bool lhwmHas);

void ValidateFrequencyPaths();
void PollClockSensors();
void PollLHWMStats();       // CPU temperature / power / fan
void PollGpuStats();        // selected GPU: native first, LHWM fallback
void PollOtherGpus();       // g_otherGpus, from g_Config.extraGpus

void SelectGpu(int index);  // settings UI
void InitNativeGpus();      // DXGI list, available before LHWM loads
void ApplyLhwmScan();       // main thread, once g_lhwmScanReady is set
