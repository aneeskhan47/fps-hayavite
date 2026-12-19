// Intel GPU telemetry through IGCL, the Intel Graphics Control Library (ControlLib.dll,
// installed with the Intel graphics driver). IGCL covers Arc A / B-series and the integrated
// graphics of 12th-gen Core and newer; on older Intel graphics the metrics are reported as
// unsupported and the vendor-neutral Windows sources (and LibreHardwareMonitor) fill in.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "gpu/gpu_vendor.h"

#include <windows.h>

#include <mutex>
#include <vector>

#include "igcl_api.h"

namespace gpu {
namespace igcl {
namespace {

struct Device {
    ctl_device_adapter_handle_t h = nullptr;
    bool integrated = false;
    std::vector<ctl_mem_handle_t> mem;  // VRAM modules (discrete cards)
    bool clock = false;
    // previous counter snapshot, for power (energy) and usage (busy time)
    bool   havePrev = false;
    double prevTime = 0, prevEnergy = -1, prevActivity = -1;
};

ctl_api_handle_t     g_api = nullptr;
std::vector<Device*> g_devices;
std::vector<bool>    g_claimed;
std::mutex           g_mutex;

double Value(const ctl_oc_telemetry_item_t& it)
{
    switch (it.type) {
    case CTL_DATA_TYPE_INT8:   return it.value.data8;
    case CTL_DATA_TYPE_UINT8:  return it.value.datau8;
    case CTL_DATA_TYPE_INT16:  return it.value.data16;
    case CTL_DATA_TYPE_UINT16: return it.value.datau16;
    case CTL_DATA_TYPE_INT32:  return it.value.data32;
    case CTL_DATA_TYPE_UINT32: return it.value.datau32;
    case CTL_DATA_TYPE_INT64:  return (double)it.value.data64;
    case CTL_DATA_TYPE_UINT64: return (double)it.value.datau64;
    case CTL_DATA_TYPE_FLOAT:  return it.value.datafloat;
    case CTL_DATA_TYPE_DOUBLE: return it.value.datadouble;
    default:                   return -1.0;
    }
}

bool Telemetry(const Device* d, ctl_power_telemetry_t& t)
{
    t = {};
    t.Size = sizeof(t);
    t.Version = 1;
    return ctlPowerTelemetryGet(d->h, &t) == CTL_RESULT_SUCCESS;
}

double ClockOf(const ctl_power_telemetry_t& t)
{
    const auto& c = t.gpuCurrentClockFrequency;
    if (!c.bSupported || c.units != CTL_UNITS_FREQUENCY_MHZ) return -1.0;
    const double v = Value(c);
    return v > 0 ? v : -1.0;
}

} // namespace

bool Load()
{
    if (g_api) return true;
    // ctlInit loads ControlLib.dll from System32 (cApiWrapper.cpp). Level Zero is needed for
    // the telemetry calls; retry without it so at least the device list works on odd setups.
    ctl_init_args_t a = {};
    a.Size = sizeof(a);
    a.Version = 0;
    a.AppVersion = CTL_MAKE_VERSION(CTL_IMPL_MAJOR_VERSION, CTL_IMPL_MINOR_VERSION);
    a.flags = CTL_INIT_FLAG_USE_LEVEL_ZERO;
    if (ctlInit(&a, &g_api) != CTL_RESULT_SUCCESS || !g_api) {
        g_api = nullptr;
        a.flags = 0;
        if (ctlInit(&a, &g_api) != CTL_RESULT_SUCCESS || !g_api) { g_api = nullptr; return false; }
    }

    uint32_t n = 0;
    if (ctlEnumerateDevices(g_api, &n, nullptr) == CTL_RESULT_SUCCESS && n > 0) {
        std::vector<ctl_device_adapter_handle_t> hs(n);
        if (ctlEnumerateDevices(g_api, &n, hs.data()) == CTL_RESULT_SUCCESS) {
            for (uint32_t i = 0; i < n && i < hs.size(); i++) {
                if (!hs[i]) continue;
                Device* d = new Device;
                d->h = hs[i];
                g_devices.push_back(d);
            }
        }
    }
    g_claimed.assign(g_devices.size(), false);
    if (g_devices.empty()) { Unload(); return false; }
    return true;
}

void Unload()
{
    std::lock_guard<std::mutex> lk(g_mutex);
    for (Device* d : g_devices) delete d;  // handles belong to the API instance
    g_devices.clear();
    g_claimed.clear();
    if (g_api) { ctlClose(g_api); g_api = nullptr; }
}

void* FindDevice(uint32_t luidLow, int32_t luidHigh)
{
    for (size_t i = 0; i < g_devices.size(); i++) {
        if (g_claimed[i]) continue;
        Device* d = g_devices[i];
        LUID luid = {};
        ctl_device_adapter_properties_t p = {};
        p.Size = sizeof(p);
        p.pDeviceID = &luid;
        p.device_id_size = sizeof(luid);
        if (ctlGetDeviceProperties(d->h, &p) != CTL_RESULT_SUCCESS) continue;
        if (p.device_type != CTL_DEVICE_TYPE_GRAPHICS) continue;
        if (luid.LowPart != luidLow || luid.HighPart != luidHigh) continue;

        g_claimed[i] = true;
        d->integrated = (p.graphics_adapter_properties & CTL_ADAPTER_PROPERTIES_FLAG_INTEGRATED) != 0;
        if (!d->integrated) {  // integrated graphics use shared system memory: PDH covers it
            uint32_t m = 0;
            if (ctlEnumMemoryModules(d->h, &m, nullptr) == CTL_RESULT_SUCCESS && m > 0) {
                d->mem.resize(m);
                if (ctlEnumMemoryModules(d->h, &m, d->mem.data()) != CTL_RESULT_SUCCESS) d->mem.clear();
                else d->mem.resize(m);
            }
        }
        ctl_power_telemetry_t t;
        d->clock = Telemetry(d, t) && ClockOf(t) > 0;
        return d;
    }
    return nullptr;
}

bool HasClock(void* dev) { return dev && static_cast<Device*>(dev)->clock; }

bool Read(void* dev, VendorReading& r)
{
    Device* d = static_cast<Device*>(dev);
    if (!d) return false;
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_api) return false;

    if (!d->mem.empty()) {
        uint64_t size = 0, freeB = 0;
        bool ok = true;
        for (ctl_mem_handle_t m : d->mem) {
            ctl_mem_state_t s = {};
            s.Size = sizeof(s);
            if (ctlMemoryGetState(m, &s) != CTL_RESULT_SUCCESS) { ok = false; break; }
            size += s.size;
            freeB += s.free;
        }
        if (ok && size > 0 && freeB <= size) {
            constexpr double GiB = 1024.0 * 1024.0 * 1024.0;
            r.vramTotalGB = (float)(size / GiB);
            r.vramUsedGB  = (float)((size - freeB) / GiB);
        }
    }

    ctl_power_telemetry_t t;
    if (!Telemetry(d, t)) return true;

    if (t.gpuCurrentTemperature.bSupported && t.gpuCurrentTemperature.units == CTL_UNITS_TEMPERATURE_CELSIUS) {
        const double v = Value(t.gpuCurrentTemperature);
        if (v > 0) r.tempC = (float)v;
    }
    const double mhz = ClockOf(t);
    if (mhz > 0) r.clockMHz = (float)mhz;
    for (const auto& f : t.fanSpeed) {
        if (!f.bSupported || f.units != CTL_UNITS_ANGULAR_SPEED_RPM) continue;
        const double v = Value(f);
        if (v >= 0) { r.fanRpm = (float)v; break; }  // first fan; 0 = stopped
    }

    // Power and usage are counters: energy in joules and busy time in seconds, read against
    // the telemetry timestamp. GPU (chip) energy as Intel's own tools show it; card energy
    // where that is all there is.
    if (t.timeStamp.bSupported) {
        const double now = Value(t.timeStamp);
        const auto& e = t.gpuEnergyCounter.bSupported ? t.gpuEnergyCounter : t.totalCardEnergyCounter;
        const double energy   = e.bSupported ? Value(e) : -1.0;
        const double activity = t.globalActivityCounter.bSupported ? Value(t.globalActivityCounter) : -1.0;
        if (d->havePrev) {
            if (energy >= 0 && d->prevEnergy >= 0) {
                const double w = CounterRate(d->prevEnergy, d->prevTime, energy, now);
                if (w >= 0 && w < 2000) r.powerW = (float)w;
            }
            if (activity >= 0 && d->prevActivity >= 0) {
                const double busy = CounterRate(d->prevActivity, d->prevTime, activity, now);
                if (busy >= 0) r.usagePct = (float)(busy > 1.0 ? 100.0 : busy * 100.0);
            }
        }
        d->havePrev = true;
        d->prevTime = now;
        d->prevEnergy = energy;
        d->prevActivity = activity;
    }
    return true;
}

float ReadClockMHz(void* dev)
{
    Device* d = static_cast<Device*>(dev);
    if (!d || !d->clock) return -1.f;
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_api) return -1.f;
    ctl_power_telemetry_t t;
    return Telemetry(d, t) ? (float)ClockOf(t) : -1.f;
}

} // namespace igcl
} // namespace gpu
