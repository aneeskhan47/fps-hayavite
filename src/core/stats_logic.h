// Decision logic behind GPU selection, metric availability and clock sparklines.
// Kept free of UI and global state so it can be unit tested.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Settings-tab state of a metric: native reading present -> OK; otherwise it depends on LHWM.
enum MetricState { METRIC_OK, METRIC_LOADING, METRIC_UNAVAILABLE };
MetricState EvaluateMetricState(bool haveGpu, bool nativeHas, bool lhwmFinished, bool lhwmAvailable,
                                bool lhwmHas);

// The GPU to monitor out of `names` (list order): the saved name first (stable across driver /
// enumeration order changes; savedIndex breaks ties between identical GPUs), else the index saved
// by v1.x, which pointed into LibreHardwareMonitor's name-sorted list. 0 if nothing matches.
int ResolveGpuIndex(const std::vector<std::string>& names, const char* savedName, int savedIndex);

// A GPU list entry as seen when attaching an LHWM GPU node to it.
struct GpuAttachSlot {
    std::string name;
    int      nativeIndex = -1;  // -1 = LHWM-only entry (never a target)
    uint32_t vendorId    = 0;   // PCI vendor of the native adapter
    bool     claimed     = false;
};
// Entry an LHWM GPU node's sensors belong to: the unclaimed native entry with the same name,
// else the only unclaimed native entry of the same vendor. -1 = none (add it as LHWM-only).
int MatchLhwmGpuNode(const std::vector<GpuAttachSlot>& slots, const char* nodeName, uint32_t nodeVendor);

// Clock "sensor paths" served by gpu_native instead of LHWM start with "native:".
bool IsNativeClockPath(const char* p);

// True if p is one of the (display name, path) options.
bool FreqPathValid(const char* p, const std::vector<std::pair<std::string, std::string>>& opts);

// Appends v to a fixed-size history, dropping the oldest value when full.
void SparkPush(float* buf, int& n, int cap, float v);

// Battery state from GetSystemPowerStatus() fields (ACLineStatus, BatteryFlag, BatteryLifePercent).
struct BatteryReading {
    bool present   = false;  // the system has a battery
    int  percent   = -1;     // 0..100, -1 = unknown
    bool pluggedIn = false;  // on AC power
    bool charging  = false;
};

// "|"-separated GPU name list (extra GPUs shown on the overlay). Names never contain '|'.
bool NameListContains(const char* list, const char* name);
// Adds or removes name; returns false (list unchanged) if the result would not fit in cap.
bool NameListSet(char* list, size_t cap, const char* name, bool present);

BatteryReading ParsePowerStatus(unsigned char acLineStatus, unsigned char batteryFlag,
                                unsigned char lifePercent);
