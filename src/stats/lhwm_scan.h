// LibreHardwareMonitor sensor scan (runs on a background thread at startup).
#pragma once

#include "stats/gpu_info.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// LHWM sensor scan. Built on the background init thread, then applied on the main thread
// (ApplyLhwmScan) so the UI never reads sensor paths or the GPU list while they change.
struct LhwmGpuNode {
    GpuInfo  info;
    uint32_t vendorId = 0;  // from the sensor path: 0x10DE / 0x1002 / 0x8086, 0 = unknown
};
struct LhwmScan {
    bool ok = false;
    std::string cpuTempPath, cpuPowerPath, cpuFanPath;
    std::vector<std::pair<std::string, std::string>> cpuClockOpts;
    std::vector<LhwmGpuNode> gpus;
};

extern LhwmScan          g_lhwmScan;       // owned by the init thread until g_lhwmScanReady
extern std::atomic<bool> g_lhwmScanReady;

// Thread entry: scans LHWM sensors into g_lhwmScan, then sets g_lhwmScanReady.
void LhwmBackgroundInitThread();
