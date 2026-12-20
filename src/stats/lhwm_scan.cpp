#include "stats/lhwm_scan.h"

#include "core/sensor_names.h"
#include "lhwm-cpp-wrapper.h"

#include <tuple>

LhwmScan          g_lhwmScan;
std::atomic<bool> g_lhwmScanReady{false};

// ═══════════════════════════════════════════════════════════════════════════
// LibreHardwareMonitor (LHWM) — cross-vendor hardware monitoring
// ═══════════════════════════════════════════════════════════════════════════
static bool InitLHWM(LhwmScan& scan)
{
    try {
        auto sensors = LHWM::GetHardwareSensorMap();
        if (sensors.empty()) return false;

        auto& gpus = scan.gpus;
        auto findGpu = [&](const char* name) -> int {
            for (size_t i = 0; i < gpus.size(); i++)
                if (strcmp(gpus[i].info.name, name) == 0) return (int)i;
            return -1;
        };
        
        // The map structure from lhwm-cpp-wrapper is:
        // Key (map key) = Hardware name (e.g., "AMD Ryzen 9 5900HS...")
        // Value = vector<tuple<sensorName, sensorType, sensorPath>>
        //   tuple[0] = Sensor name (e.g., "CPU Core #1", "GPU Core")
        //   tuple[1] = Sensor type (e.g., "Temperature", "Load")
        //   tuple[2] = Sensor path (e.g., "/amdcpu/0/temperature/0")
        
        std::string cpuTempFallbackPath;
        int         cpuTempFallbackPri = -1;
        
        for (const auto& [hardwareName, sensorList] : sensors) {
            // Check if this is CPU or GPU hardware by hardware name
            bool isCpuHardware = (hardwareName.find("Ryzen") != std::string::npos ||
                                  hardwareName.find("Intel") != std::string::npos ||
                                  hardwareName.find("CPU") != std::string::npos ||
                                  hardwareName.find("Core") != std::string::npos);
            
            bool isGpuHardware = IsLhwmGpuHardwareNode(hardwareName);
            
            // If this is a GPU hardware node (discrete or integrated), find or create list entry
            int gpuIndex = -1;
            if (isGpuHardware && gpus.size() < MAX_GPUS) {
                // Clean the hardware name - LHWM may return "Name : /path", we only want the name
                std::string cleanName = hardwareName;
                size_t colonPos = cleanName.find(" : ");
                if (colonPos != std::string::npos) {
                    cleanName = cleanName.substr(0, colonPos);
                }
                
                gpuIndex = findGpu(cleanName.c_str());
                if (gpuIndex < 0) {
                    // New GPU - add to list
                    gpuIndex = (int)gpus.size();
                    gpus.emplace_back();
                    snprintf(gpus[gpuIndex].info.name, sizeof(gpus[gpuIndex].info.name), "%s", cleanName.c_str());
                    gpus[gpuIndex].info.tempPath.clear();
                    gpus[gpuIndex].info.loadPath.clear();
                    gpus[gpuIndex].info.loadPathPri = -1;
                    gpus[gpuIndex].info.vramUsedPath.clear();
                    gpus[gpuIndex].info.vramTotalPath.clear();
                    gpus[gpuIndex].info.vramTotalPri = -1;
                    gpus[gpuIndex].info.powerPath.clear();
                    gpus[gpuIndex].info.fanPath.clear();
                }
            }
            
            // Iterate through all sensors for this hardware
            for (const auto& sensorInfo : sensorList) {
                const auto& [sensorName, sensorType, sensorPath] = sensorInfo;
                
                // Also detect by path pattern
                bool isCpuPath = (sensorPath.find("/amdcpu/") != std::string::npos ||
                                  sensorPath.find("/intelcpu/") != std::string::npos);
                bool isGpuPath = (sensorPath.find("/gpu-nvidia/") != std::string::npos ||
                                  sensorPath.find("/gpu-amd/") != std::string::npos ||
                                  sensorPath.find("/gpu-intel/") != std::string::npos);
                
                // CPU fan — search all non-GPU hardware for a fan sensor named "CPU"
                if (sensorType == "Fan" && !isGpuPath && scan.cpuFanPath.empty()) {
                    std::string nl;
                    nl.reserve(sensorName.size());
                    for (char c : sensorName) nl += (char)tolower((unsigned char)c);
                    if (nl.find("cpu") != std::string::npos)
                        scan.cpuFanPath = sensorPath;
                }

                // CPU power sensors
                if ((isCpuHardware || isCpuPath) && !isGpuPath && sensorType == "Power") {
                    if (sensorName.find("Package") != std::string::npos) {
                        scan.cpuPowerPath = sensorPath;
                    } else if (scan.cpuPowerPath.empty()) {
                        scan.cpuPowerPath = sensorPath;
                    }
                }

                // CPU temperature sensors
                if ((isCpuHardware || isCpuPath) && sensorType == "Temperature") {
                    // Priority order for CPU temp (matching Task Manager):
                    // 1. AMD SoC ("Soc") — not "Socket" (false positive on substring "Soc")
                    // 2. "Package" - Intel package temp
                    // 3. Fallback: prefer Core (Tctl/Tdie), then other Tdie/Tctl, then CCD, else any
                    if (IsAmdSocCpuTempSensorName(sensorName)) {
                        scan.cpuTempPath = sensorPath;  // Best choice for AMD (when present)
                    } else if (scan.cpuTempPath.empty() &&
                               sensorName.find("Package") != std::string::npos) {
                        scan.cpuTempPath = sensorPath;  // Best choice for Intel
                    } else if (scan.cpuTempPath.empty()) {
                        int p = CpuTempFallbackPriority(sensorName);
                        if (p > cpuTempFallbackPri) {
                            cpuTempFallbackPath = sensorPath;
                            cpuTempFallbackPri = p;
                        }
                    }
                }
                
                // GPU sensors - store in the GPU's entry
                if (gpuIndex >= 0) {
                    if (!gpus[gpuIndex].vendorId) {
                        if (sensorPath.find("/gpu-nvidia/") != std::string::npos)     gpus[gpuIndex].vendorId = 0x10DE;
                        else if (sensorPath.find("/gpu-amd/") != std::string::npos)   gpus[gpuIndex].vendorId = 0x1002;
                        else if (sensorPath.find("/gpu-intel/") != std::string::npos) gpus[gpuIndex].vendorId = 0x8086;
                    }
                    if (sensorType == "Temperature") {
                        // Prefer "GPU Core" exactly, avoid "Hot Spot" (matches Task Manager)
                        bool isHotSpot = (sensorName.find("Hot Spot") != std::string::npos ||
                                          sensorName.find("Hotspot") != std::string::npos);
                        bool isGpuCore = (sensorName == "GPU Core" || 
                                          sensorName.find("GPU Core") != std::string::npos);
                        
                        if (isGpuCore && !isHotSpot) {
                            gpus[gpuIndex].info.tempPath = sensorPath;  // Best choice
                        } else if (gpus[gpuIndex].info.tempPath.empty() && !isHotSpot) {
                            gpus[gpuIndex].info.tempPath = sensorPath;  // Fallback (not hotspot)
                        }
                    }
                    else if (sensorType == "Load") {
                        // Priority: 2=exact "GPU Core", 1=contains "GPU Core", 0=any other (first fallback)
                        // This prevents "GPU Memory Controller", "GPU Bus", "GPU Video Engine", etc.
                        // from overwriting the correct 3D-engine load sensor.
                        int pri = (sensorName == "GPU Core") ? 2
                                : (sensorName.find("GPU Core") != std::string::npos) ? 1
                                : 0;
                        if (pri > gpus[gpuIndex].info.loadPathPri) {
                            gpus[gpuIndex].info.loadPath    = sensorPath;
                            gpus[gpuIndex].info.loadPathPri = pri;
                        }
                    }
                    else if (sensorType == "SmallData" || sensorType == "Data") {
                        if (sensorName.find("Memory Used") != std::string::npos ||
                            sensorName.find("GPU Memory Used") != std::string::npos) {
                            gpus[gpuIndex].info.vramUsedPath = sensorPath;
                        }
                        else {
                            int totPri = VramTotalSensorPriority(sensorName);
                            if (totPri >= 0 && totPri > gpus[gpuIndex].info.vramTotalPri) {
                                gpus[gpuIndex].info.vramTotalPath = sensorPath;
                                gpus[gpuIndex].info.vramTotalPri = totPri;
                            }
                        }
                    }
                    else if (sensorType == "Clock") {
                        // VRAM/memory clocks are inconsistent in LHWM; only list GPU core clocks.
                        if (IsGpuMemoryClockSensor(sensorName))
                            continue;
                        bool dup = false;
                        for (const auto& e : gpus[gpuIndex].info.coreClockOpts)
                            if (e.second == sensorPath) { dup = true; break; }
                        if (!dup)
                            gpus[gpuIndex].info.coreClockOpts.push_back({ sensorName, sensorPath });
                    }
                    else if (sensorType == "Power") {
                        // Prefer Package power; fall back to first available power sensor
                        if (sensorName.find("Package") != std::string::npos ||
                            gpus[gpuIndex].info.powerPath.empty()) {
                            gpus[gpuIndex].info.powerPath = sensorPath;
                        }
                    }
                    else if (sensorType == "Fan") {
                        // Prefer "GPU Fan" (summary); fall back to first fan sensor found
                        if (sensorName == "GPU Fan" || gpus[gpuIndex].info.fanPath.empty()) {
                            gpus[gpuIndex].info.fanPath = sensorPath;
                        }
                    }
                }

                if (sensorType == "Clock") {
                    if ((isCpuHardware || isCpuPath) && !isGpuPath) {
                        bool dup = false;
                        for (const auto& e : scan.cpuClockOpts)
                            if (e.second == sensorPath) { dup = true; break; }
                        if (!dup)
                            scan.cpuClockOpts.push_back({ sensorName, sensorPath });
                    }
                }
            }
        }
        
        // Use fallback CPU temp if needed
        if (scan.cpuTempPath.empty() && !cpuTempFallbackPath.empty()) {
            scan.cpuTempPath = cpuTempFallbackPath;
        }
        
        return !scan.cpuTempPath.empty() || !gpus.empty();
    }
    catch (...) {
        return false;
    }
}

void LhwmBackgroundInitThread()
{
    LhwmScan scan;
    bool ok = false;
    try {
        ok = InitLHWM(scan);
    } catch (...) {
        ok = false;
    }
    scan.ok = ok;
    g_lhwmScan = std::move(scan);
    g_lhwmScanReady.store(true, std::memory_order_release);  // main thread applies it (ApplyLhwmScan)
}
