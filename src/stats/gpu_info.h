// GPU list entry: a native adapter (gpu_native) and/or an LHWM GPU node with its sensor paths.
#pragma once

#include <string>
#include <utility>
#include <vector>

#define MAX_GPUS 8

struct GpuInfo {
    char name[256];
    std::string tempPath;      // LHWM sensor path for temperature
    std::string loadPath;      // LHWM sensor path for GPU load
    int         loadPathPri  = -1; // higher = better match: 2=exact "GPU Core", 1=contains "GPU Core", 0=fallback
    std::string vramUsedPath;  // LHWM sensor path for VRAM used
    std::string vramTotalPath; // LHWM sensor path for VRAM total
    int         vramTotalPri = -1; // higher = better match (see VramTotalSensorPriority)
    std::string powerPath;         // LHWM sensor path for GPU power (Watts)
    std::string fanPath;           // LHWM sensor path for GPU fan speed (RPM)
    std::vector<std::pair<std::string, std::string>> coreClockOpts; // display name, path
    int         nativeIndex = -1;  // index into gpu::Adapters(), -1 = LHWM-only GPU
};
