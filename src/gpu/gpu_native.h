// Native GPU telemetry without a kernel driver or the .NET runtime.
//
// Sources, best first per metric:
//   - NVML (nvml.dll, ships with the NVIDIA driver): usage, temperature, VRAM, power, core clock
//   - D3DKMT adapter / node perf data (WDDM 2.4+, what Task Manager uses): temperature, fan RPM,
//     3D engine clock — vendor neutral
//   - PDH "GPU Engine" / "GPU Adapter Memory" counters (what Task Manager uses): usage and
//     dedicated VRAM — vendor neutral
//   - DXGI: adapter list, names, dedicated VRAM size
//
// Readings are taken on a background thread so slow sources never stall rendering.
// Anything a source cannot provide is reported as negative, so callers can fall back
// (FPS Hayavite falls back to LibreHardwareMonitor sensors).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gpu {

struct Adapter {
    std::string name;            // UTF-8 DXGI description, e.g. "NVIDIA GeForce RTX 4060"
    uint32_t    vendorId = 0;    // PCI vendor: 0x10DE NVIDIA, 0x1002 AMD, 0x8086 Intel
    uint32_t    luidLow  = 0;
    int32_t     luidHigh = 0;
    uint64_t    dedicatedVramBytes = 0;
    bool        hasNvml  = false;  // matched to an NVML device (NVIDIA)
    bool        hasClock = false;  // a native core clock source exists
};

// Latest readings for the active adapter. Negative = not available from a native source.
struct Sample {
    float usagePct     = -1.f;
    float tempC        = -1.f;
    float vramUsedGB   = -1.f;  // GiB, like the rest of the overlay
    float vramTotalGB  = -1.f;
    float powerW       = -1.f;
    float fanRpm       = -1.f;
    float coreClockMHz = -1.f;
};

// Enumerates hardware adapters and starts the sampler thread. Returns false if no
// hardware adapter was found (then nothing is running).
bool Init();
void Shutdown();

// Immutable after Init().
const std::vector<Adapter>& Adapters();

// Which adapter to sample (index into Adapters()); -1 stops sampling.
void SetActiveAdapter(int index);

Sample GetSample();

// Other adapters to sample once per second (usage, temperature, VRAM, power, fan; no clock), for
// showing several GPUs at once. Indices into Adapters(); an empty list stops it.
void SetExtraAdapters(const std::vector<int>& indices);
// Latest readings of an adapter passed to SetExtraAdapters (all negative until the first).
Sample GetAdapterSample(int index);

} // namespace gpu
