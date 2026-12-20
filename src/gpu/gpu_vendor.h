// Vendor GPU libraries that ship with the driver, used by gpu_native.cpp:
//   - AMD ADLX (amdadlx64.dll, Adrenalin driver, RDNA and newer)       -> gpu_adlx.cpp
//   - Intel IGCL (ControlLib.dll, Arc and Alder Lake-era graphics or newer) -> gpu_igcl.cpp
// (NVIDIA's NVML lives in gpu_native.cpp.) All are loaded at runtime from System32; when a
// library, device or metric is missing the reading stays negative and the caller falls back
// to the vendor-neutral Windows sources, then to LibreHardwareMonitor (older GPUs).
#pragma once

#include <cstdint>

namespace gpu {

// One reading; negative = not available.
struct VendorReading {
    float usagePct    = -1.f;
    float tempC       = -1.f;
    float powerW      = -1.f;
    float fanRpm      = -1.f;
    float clockMHz    = -1.f;
    float vramUsedGB  = -1.f;
    float vramTotalGB = -1.f;
};

// Rate of a monotonic counter between two snapshots (e.g. joules over seconds = watts);
// negative when it cannot be computed (first sample, no time passed, counter reset).
double CounterRate(double prevValue, double prevTime, double value, double time);

namespace adlx {
bool  Load();     // false if the AMD driver offers no ADLX
void  Unload();   // releases every device handle
// The ADLX GPU behind a DXGI adapter (by LUID). With no LUID support in an older driver, the
// only AMD GPU is matched when there is exactly one on each side. Null if none.
void* FindDevice(uint32_t luidLow, int32_t luidHigh, bool onlyAmdAdapter);
bool  HasClock(void* dev);
bool  Read(void* dev, VendorReading& r);  // everything but the clock
float ReadClockMHz(void* dev);            // -1 if unavailable
} // namespace adlx

namespace igcl {
bool  Load();     // false if the Intel driver offers no IGCL
void  Unload();
void* FindDevice(uint32_t luidLow, int32_t luidHigh);
bool  HasClock(void* dev);
bool  Read(void* dev, VendorReading& r);
float ReadClockMHz(void* dev);
} // namespace igcl

} // namespace gpu
