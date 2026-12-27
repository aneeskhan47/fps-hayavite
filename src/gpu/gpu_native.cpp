// Native GPU telemetry — see gpu_native.h.

#include "gpu_native.h"
#include "gpu_vendor.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cwchar>
#include <map>
#include <mutex>
#include <thread>

#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "pdh.lib")

namespace gpu {
namespace {

// ─────────────────────────────────────────────────────────────────────────────
// D3DKMT (gdi32.dll). Declared here rather than via <d3dkmthk.h>, which drags in
// kernel-mode headers. Layouts match the Windows SDK (shared/d3dkmthk.h, d3dkmdt.h).
// ─────────────────────────────────────────────────────────────────────────────
typedef LONG NTSTATUS_;
typedef UINT D3DKMT_HANDLE_;

enum : UINT {
    KMTQAITYPE_ADAPTERADDRESS_  = 6,
    KMTQAITYPE_NODEMETADATA_    = 25,
    KMTQAITYPE_NODEPERFDATA_    = 61,
    KMTQAITYPE_ADAPTERPERFDATA_ = 62,
};
enum : UINT { DXGK_ENGINE_TYPE_3D_ = 1 };

struct KmtOpenAdapterFromLuid { LUID AdapterLuid; D3DKMT_HANDLE_ hAdapter; };
struct KmtCloseAdapter        { D3DKMT_HANDLE_ hAdapter; };
struct KmtQueryAdapterInfo {
    D3DKMT_HANDLE_ hAdapter;
    UINT           Type;
    void*          pPrivateDriverData;
    UINT           PrivateDriverDataSize;
};
struct KmtAdapterAddress { UINT BusNumber, DeviceNumber, FunctionNumber; };
struct KmtNodeMetadata {
    UINT NodeOrdinalAndAdapterIndex;  // high word: physical adapter, low word: node ordinal
    UINT EngineType;
    WCHAR FriendlyName[32];
    UINT32 Flags;
    BOOLEAN GpuMmuSupported;
    BOOLEAN IoMmuSupported;
};
struct KmtNodePerfData {
    UINT32    NodeOrdinal;
    UINT32    PhysicalAdapterIndex;
    ULONGLONG Frequency;       // Hz
    ULONGLONG MaxFrequency;
    ULONGLONG MaxFrequencyOC;
    ULONG     Voltage;
    ULONG     VoltageMax;
    ULONG     VoltageMaxOC;
    ULONGLONG MaxTransitionLatency;
};
struct KmtAdapterPerfData {
    UINT32    PhysicalAdapterIndex;
    ULONGLONG MemoryFrequency;
    ULONGLONG MaxMemoryFrequency;
    ULONGLONG MaxMemoryFrequencyOC;
    ULONGLONG MemoryBandwidth;
    ULONGLONG PCIEBandwidth;
    ULONG     FanRPM;
    ULONG     Power;           // tenths of a percent (not watts)
    ULONG     Temperature;     // deci-Celsius
    UCHAR     PowerStateOverride;
};

using PFN_OpenAdapterFromLuid = NTSTATUS_ (APIENTRY*)(KmtOpenAdapterFromLuid*);
using PFN_CloseAdapter        = NTSTATUS_ (APIENTRY*)(const KmtCloseAdapter*);
using PFN_QueryAdapterInfo    = NTSTATUS_ (APIENTRY*)(const KmtQueryAdapterInfo*);

PFN_OpenAdapterFromLuid pOpenAdapterFromLuid = nullptr;
PFN_CloseAdapter        pCloseAdapter        = nullptr;
PFN_QueryAdapterInfo    pQueryAdapterInfo    = nullptr;

bool LoadKmt()
{
    HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
    if (!gdi) gdi = LoadLibraryExW(L"gdi32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!gdi) return false;
    pOpenAdapterFromLuid = (PFN_OpenAdapterFromLuid)GetProcAddress(gdi, "D3DKMTOpenAdapterFromLuid");
    pCloseAdapter        = (PFN_CloseAdapter)GetProcAddress(gdi, "D3DKMTCloseAdapter");
    pQueryAdapterInfo    = (PFN_QueryAdapterInfo)GetProcAddress(gdi, "D3DKMTQueryAdapterInfo");
    return pOpenAdapterFromLuid && pCloseAdapter && pQueryAdapterInfo;
}

bool KmtQuery(D3DKMT_HANDLE_ h, UINT type, void* data, UINT size)
{
    if (!pQueryAdapterInfo || !h) return false;
    KmtQueryAdapterInfo q = { h, type, data, size };
    return pQueryAdapterInfo(&q) >= 0;
}

// ─────────────────────────────────────────────────────────────────────────────
// NVML (nvml.dll, installed with the NVIDIA driver). Loaded dynamically from
// absolute locations only; nothing is required at build time.
// ─────────────────────────────────────────────────────────────────────────────
typedef int   nvmlReturn_t;
typedef void* nvmlDevice_t;
constexpr nvmlReturn_t NVML_SUCCESS_ = 0;
constexpr int NVML_TEMPERATURE_GPU_ = 0;
constexpr int NVML_CLOCK_GRAPHICS_  = 0;

struct nvmlPciInfo_t {
    char busIdLegacy[16];
    unsigned int domain;
    unsigned int bus;
    unsigned int device;
    unsigned int pciDeviceId;
    unsigned int pciSubSystemId;
    char busId[32];
};
struct nvmlUtilization_t { unsigned int gpu; unsigned int memory; };
struct nvmlMemory_t      { unsigned long long total, free, used; };

struct Nvml {
    HMODULE dll = nullptr;
    nvmlReturn_t (*Init)() = nullptr;
    nvmlReturn_t (*Shutdown)() = nullptr;
    nvmlReturn_t (*GetCount)(unsigned int*) = nullptr;
    nvmlReturn_t (*GetHandleByIndex)(unsigned int, nvmlDevice_t*) = nullptr;
    nvmlReturn_t (*GetPciInfo)(nvmlDevice_t, nvmlPciInfo_t*) = nullptr;
    nvmlReturn_t (*GetUtilization)(nvmlDevice_t, nvmlUtilization_t*) = nullptr;
    nvmlReturn_t (*GetMemoryInfo)(nvmlDevice_t, nvmlMemory_t*) = nullptr;
    nvmlReturn_t (*GetTemperature)(nvmlDevice_t, int, unsigned int*) = nullptr;
    nvmlReturn_t (*GetPowerUsage)(nvmlDevice_t, unsigned int*) = nullptr;
    nvmlReturn_t (*GetClockInfo)(nvmlDevice_t, int, unsigned int*) = nullptr;
    bool ready = false;
} g_nvml;

template <typename T> void Bind(T& fn, const char* name) { fn = (T)GetProcAddress(g_nvml.dll, name); }

bool LoadNvml()
{
    // DCH drivers install nvml.dll into System32; older drivers used the NVSMI folder.
    g_nvml.dll = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g_nvml.dll) {
        wchar_t pf[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"ProgramW6432", pf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) n = GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            std::wstring path = std::wstring(pf) + L"\\NVIDIA Corporation\\NVSMI\\nvml.dll";
            g_nvml.dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        }
    }
    if (!g_nvml.dll) return false;

    Bind(g_nvml.Init, "nvmlInit_v2");
    Bind(g_nvml.Shutdown, "nvmlShutdown");
    Bind(g_nvml.GetCount, "nvmlDeviceGetCount_v2");
    Bind(g_nvml.GetHandleByIndex, "nvmlDeviceGetHandleByIndex_v2");
    Bind(g_nvml.GetPciInfo, "nvmlDeviceGetPciInfo_v3");
    if (!g_nvml.GetPciInfo) Bind(g_nvml.GetPciInfo, "nvmlDeviceGetPciInfo_v2");
    Bind(g_nvml.GetUtilization, "nvmlDeviceGetUtilizationRates");
    Bind(g_nvml.GetMemoryInfo, "nvmlDeviceGetMemoryInfo");
    Bind(g_nvml.GetTemperature, "nvmlDeviceGetTemperature");
    Bind(g_nvml.GetPowerUsage, "nvmlDeviceGetPowerUsage");
    Bind(g_nvml.GetClockInfo, "nvmlDeviceGetClockInfo");

    if (!g_nvml.Init || !g_nvml.Shutdown || !g_nvml.GetCount || !g_nvml.GetHandleByIndex ||
        !g_nvml.GetPciInfo || g_nvml.Init() != NVML_SUCCESS_) {
        FreeLibrary(g_nvml.dll);
        g_nvml = Nvml{};
        return false;
    }
    g_nvml.ready = true;
    return true;
}

void UnloadNvml()
{
    if (g_nvml.ready) g_nvml.Shutdown();
    if (g_nvml.dll) FreeLibrary(g_nvml.dll);
    g_nvml = Nvml{};
}

// ─────────────────────────────────────────────────────────────────────────────
// Adapter state
// ─────────────────────────────────────────────────────────────────────────────
struct AdapterState {
    D3DKMT_HANDLE_ kmt = 0;
    int   node3D = -1;            // 3D engine node ordinal for the clock
    bool  kmtPerf = false;        // adapter perf data query works
    bool  fanSeen = false;        // driver reported a non-zero fan speed at least once
    nvmlDevice_t nvml = nullptr;
    void* adlx = nullptr;         // AMD device (gpu_adlx.cpp)
    void* igcl = nullptr;         // Intel device (gpu_igcl.cpp)
    bool  pciKnown = false;       // physical PCI location reported by the driver
    UINT  pciBus = 0, pciDev = 0, pciFn = 0;
};

std::vector<Adapter>      g_adapters;
std::vector<AdapterState> g_state;

// PDH (Task Manager's GPU counters)
PDH_HQUERY   g_pdhQuery  = nullptr;
PDH_HCOUNTER g_pdhEngine = nullptr;  // \GPU Engine(*)\Utilization Percentage
PDH_HCOUNTER g_pdhMemory = nullptr;  // \GPU Adapter Memory(*)\Dedicated Usage
bool         g_pdhCollected = false;  // last PdhCollectQueryData succeeded (once per slow tick)

std::thread             g_thread;
std::mutex              g_mutex;      // guards g_sample, g_extra*, g_wake
std::condition_variable g_cv;
bool                    g_wake = false;
std::atomic<bool>       g_running{false};
std::atomic<int>        g_active{-1};
Sample                  g_sample;
std::vector<int>        g_extraWanted;   // adapters sampled besides the active one (SetExtraAdapters)
std::vector<Sample>     g_extraSamples;  // per adapter index; only entries in g_extraWanted are kept fresh

std::atomic<bool>       g_live{false};        // SetSampling
std::atomic<bool>       g_wantClock{false};
std::atomic<int>        g_intervalMs{1000};
constexpr int           kProbeTicks = 3;      // readings taken while not live (rates need two)

bool InitPdh()
{
    if (PdhOpenQueryW(nullptr, 0, &g_pdhQuery) != ERROR_SUCCESS) { g_pdhQuery = nullptr; return false; }
    if (PdhAddEnglishCounterW(g_pdhQuery, L"\\GPU Engine(*)\\Utilization Percentage", 0, &g_pdhEngine) != ERROR_SUCCESS)
        g_pdhEngine = nullptr;
    if (PdhAddEnglishCounterW(g_pdhQuery, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &g_pdhMemory) != ERROR_SUCCESS)
        g_pdhMemory = nullptr;
    if (!g_pdhEngine && !g_pdhMemory) { PdhCloseQuery(g_pdhQuery); g_pdhQuery = nullptr; return false; }
    PdhCollectQueryData(g_pdhQuery);  // utilization is a rate: needs a baseline sample
    return true;
}

// Instance names look like "pid_1234_luid_0x00000000_0x0000C2A1_phys_0_eng_3_engtype_3D"
// (engines) and "luid_0x00000000_0x0000C2A1_phys_0" (adapter memory).
bool ParseLuid(const wchar_t* name, uint32_t& hi, uint32_t& lo, unsigned& phys)
{
    const wchar_t* p = wcsstr(name, L"luid_0x");
    if (!p) return false;
    phys = 0;
    return swscanf_s(p, L"luid_0x%x_0x%x_phys_%u", &hi, &lo, &phys) >= 2;
}

bool ReadCounterArray(PDH_HCOUNTER c, std::vector<BYTE>& buf, PDH_FMT_COUNTERVALUE_ITEM_W*& items, DWORD& count)
{
    DWORD size = 0;
    count = 0;
    PDH_STATUS s = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, nullptr);
    if (s != PDH_MORE_DATA || size == 0) return false;
    buf.resize(size);
    items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
    s = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items);
    return s == ERROR_SUCCESS;
}

// Task Manager's "GPU" figure: sum each engine's utilization over all processes, then
// take the busiest engine of the adapter.
void ReadPdh(const Adapter& a, float& usagePct, float& vramUsedGB)
{
    usagePct = -1.f;
    vramUsedGB = -1.f;
    if (!g_pdhQuery || !g_pdhCollected) return;

    std::vector<BYTE> buf;
    PDH_FMT_COUNTERVALUE_ITEM_W* items = nullptr;
    DWORD count = 0;

    if (g_pdhEngine && ReadCounterArray(g_pdhEngine, buf, items, count)) {
        std::map<uint64_t, double> perEngine;
        bool any = false;
        for (DWORD i = 0; i < count; i++) {
            const auto& it = items[i];
            if (it.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && it.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;
            uint32_t hi = 0, lo = 0; unsigned phys = 0;
            if (!ParseLuid(it.szName, hi, lo, phys)) continue;
            if (lo != a.luidLow || (int32_t)hi != a.luidHigh) continue;
            unsigned eng = 0;
            const wchar_t* e = wcsstr(it.szName, L"_eng_");
            if (!e || swscanf_s(e, L"_eng_%u", &eng) != 1) continue;
            perEngine[((uint64_t)phys << 32) | eng] += it.FmtValue.doubleValue;
            any = true;
        }
        if (any) {
            double best = 0.0;
            for (const auto& kv : perEngine) best = std::max(best, kv.second);
            usagePct = (float)std::clamp(best, 0.0, 100.0);
        }
    }

    if (g_pdhMemory && ReadCounterArray(g_pdhMemory, buf, items, count)) {
        double bytes = 0.0;
        bool any = false;
        for (DWORD i = 0; i < count; i++) {
            const auto& it = items[i];
            if (it.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && it.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;
            uint32_t hi = 0, lo = 0; unsigned phys = 0;
            if (!ParseLuid(it.szName, hi, lo, phys)) continue;
            if (lo != a.luidLow || (int32_t)hi != a.luidHigh) continue;
            bytes += it.FmtValue.doubleValue;
            any = true;
        }
        if (any) vramUsedGB = (float)(bytes / (1024.0 * 1024.0 * 1024.0));
    }
}

float ReadCoreClockMHz(const AdapterState& st)
{
    if (st.nvml && g_nvml.GetClockInfo) {
        unsigned int mhz = 0;
        if (g_nvml.GetClockInfo(st.nvml, NVML_CLOCK_GRAPHICS_, &mhz) == NVML_SUCCESS_) return (float)mhz;
    }
    if (adlx::HasClock(st.adlx)) {
        const float mhz = adlx::ReadClockMHz(st.adlx);
        if (mhz > 0.f) return mhz;
    }
    if (igcl::HasClock(st.igcl)) {
        const float mhz = igcl::ReadClockMHz(st.igcl);
        if (mhz > 0.f) return mhz;
    }
    if (st.node3D >= 0) {
        KmtNodePerfData nd = {};
        nd.NodeOrdinal = (UINT32)st.node3D;
        if (KmtQuery(st.kmt, KMTQAITYPE_NODEPERFDATA_, &nd, sizeof(nd)) && nd.Frequency > 0)
            return (float)((double)nd.Frequency / 1.0e6);
    }
    return -1.f;
}

void ReadSlow(const Adapter& a, AdapterState& st, Sample& s)
{
    // Vendor-neutral sources first; the vendor library overrides below (except NVIDIA usage).
    float pdhUsage = -1.f, pdhVram = -1.f;
    ReadPdh(a, pdhUsage, pdhVram);
    s.usagePct   = pdhUsage;
    s.vramUsedGB = pdhVram;
    s.vramTotalGB = a.dedicatedVramBytes ? (float)((double)a.dedicatedVramBytes / (1024.0 * 1024.0 * 1024.0)) : -1.f;
    s.tempC  = -1.f;
    s.fanRpm = -1.f;
    s.powerW = -1.f;

    if (st.kmtPerf) {
        KmtAdapterPerfData pd = {};
        if (KmtQuery(st.kmt, KMTQAITYPE_ADAPTERPERFDATA_, &pd, sizeof(pd))) {
            if (pd.Temperature > 0) s.tempC = (float)pd.Temperature / 10.f;
            // 0 RPM is ambiguous (fan-stop at idle vs. not reported): trust it only once the
            // driver has shown a real speed for this adapter.
            if (pd.FanRPM > 0) st.fanSeen = true;
            if (st.fanSeen) s.fanRpm = (float)pd.FanRPM;
        }
    }

    if (st.nvml) {
        nvmlUtilization_t u = {};
        // NVML counts time with any work on the GPU, which reads far higher than Task Manager on
        // light loads. Keep the PDH figure so the overlay and Task Manager agree.
        if (s.usagePct < 0.f && g_nvml.GetUtilization && g_nvml.GetUtilization(st.nvml, &u) == NVML_SUCCESS_)
            s.usagePct = (float)u.gpu;
        unsigned int t = 0;
        if (g_nvml.GetTemperature && g_nvml.GetTemperature(st.nvml, NVML_TEMPERATURE_GPU_, &t) == NVML_SUCCESS_)
            s.tempC = (float)t;
        nvmlMemory_t m = {};
        if (g_nvml.GetMemoryInfo && g_nvml.GetMemoryInfo(st.nvml, &m) == NVML_SUCCESS_ && m.total > 0) {
            s.vramUsedGB  = (float)((double)m.used  / (1024.0 * 1024.0 * 1024.0));
            s.vramTotalGB = (float)((double)m.total / (1024.0 * 1024.0 * 1024.0));
        }
        unsigned int mw = 0;
        if (g_nvml.GetPowerUsage && g_nvml.GetPowerUsage(st.nvml, &mw) == NVML_SUCCESS_)
            s.powerW = (float)mw / 1000.f;
    }

    // AMD (ADLX) and Intel (IGCL): whatever the driver reports overrides the generic readings.
    VendorReading v;
    const bool vendor = (st.adlx && adlx::Read(st.adlx, v)) || (st.igcl && igcl::Read(st.igcl, v));
    if (vendor) {
        if (v.usagePct    >= 0.f) s.usagePct    = v.usagePct;
        if (v.tempC       >= 0.f) s.tempC       = v.tempC;
        if (v.powerW      >= 0.f) s.powerW      = v.powerW;
        if (v.fanRpm      >= 0.f) s.fanRpm      = v.fanRpm;
        if (v.vramUsedGB  >= 0.f) s.vramUsedGB  = v.vramUsedGB;
        if (v.vramTotalGB >= 0.f) s.vramTotalGB = v.vramTotalGB;
    }
}

void Publish(int forAdapter, const Sample& s)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_active.load(std::memory_order_acquire) == forAdapter)  // drop readings of a just-replaced adapter
        g_sample = s;
}

void SamplerLoop()
{
    SetThreadDescription(GetCurrentThread(), L"FPSHayavite GPU sampler");
    int lastActive = -2;
    bool wasLive = false;
    int probesLeft = 0;
    Sample cur;
    auto nextSlow = std::chrono::steady_clock::now();

    while (g_running.load(std::memory_order_acquire)) {
        const int active = g_active.load(std::memory_order_acquire);
        const auto now = std::chrono::steady_clock::now();
        if (active != lastActive) {
            lastActive = active;
            cur = Sample{};
            nextSlow = now;
            probesLeft = kProbeTicks;
        }
        const bool live = g_live.load(std::memory_order_acquire);
        const bool wantClock = live && g_wantClock.load(std::memory_order_acquire);
        const auto interval = std::chrono::milliseconds(live ? g_intervalMs.load(std::memory_order_acquire) : 1000);
        if (live != wasLive) {
            wasLive = live;
            // Usage is a rate since the last collection: start a fresh window instead of
            // averaging over the whole pause.
            if (live && probesLeft < kProbeTicks) {
                if (g_pdhQuery) PdhCollectQueryData(g_pdhQuery);
                nextSlow = now + std::chrono::milliseconds(500);
            }
        }
        if (nextSlow > now + interval) nextSlow = now + interval;  // the interval was shortened
        if (!live && probesLeft <= 0) {
            std::unique_lock<std::mutex> lk(g_mutex);
            g_cv.wait(lk, [] { return g_wake || !g_running.load(); });
            g_wake = false;
            continue;
        }
        const bool slowTick = now >= nextSlow;
        if (slowTick) {
            // Engine utilization is a rate between two collections: collect once per tick and
            // read every adapter from it, so extra adapters do not shorten the active one's window.
            g_pdhCollected = g_pdhQuery && PdhCollectQueryData(g_pdhQuery) == ERROR_SUCCESS;
            nextSlow = now + interval;
            if (probesLeft > 0) probesLeft--;
        }
        if (active >= 0 && active < (int)g_adapters.size()) {
            AdapterState& st = g_state[active];
            if (slowTick)
                ReadSlow(g_adapters[active], st, cur);
            cur.coreClockMHz = wantClock && g_adapters[active].hasClock ? ReadCoreClockMHz(st) : -1.f;
        }
        Publish(active, cur);

        if (slowTick) {
            std::vector<int> extra;
            { std::lock_guard<std::mutex> lk(g_mutex); extra = g_extraWanted; }
            for (int i : extra) {
                if (i < 0 || i >= (int)g_adapters.size()) continue;
                Sample s;
                if (i == active) s = cur;
                else ReadSlow(g_adapters[i], g_state[i], s);
                std::lock_guard<std::mutex> lk(g_mutex);
                if ((int)g_extraSamples.size() > i) g_extraSamples[i] = s;
            }
        }

        std::unique_lock<std::mutex> lk(g_mutex);
        auto until = nextSlow;
        if (wantClock) until = std::min(until, now + interval / 2);
        g_cv.wait_until(lk, until, [] { return g_wake || !g_running.load(); });
        g_wake = false;
    }
}

std::string WideToUtf8(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

void EnumerateAdapters()
{
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory)) || !factory) return;

    IDXGIAdapter1* ad = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &ad) != DXGI_ERROR_NOT_FOUND; i++) {
        DXGI_ADAPTER_DESC1 d = {};
        if (SUCCEEDED(ad->GetDesc1(&d)) &&
            !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            d.VendorId != 0x1414 /* Microsoft Basic Render / remote display */) {
            bool dup = false;
            for (const auto& e : g_adapters)
                if (e.luidLow == d.AdapterLuid.LowPart && e.luidHigh == d.AdapterLuid.HighPart) dup = true;
            if (!dup) {
                Adapter a;
                a.name = WideToUtf8(d.Description);
                a.vendorId = d.VendorId;
                a.luidLow = d.AdapterLuid.LowPart;
                a.luidHigh = d.AdapterLuid.HighPart;
                a.dedicatedVramBytes = d.DedicatedVideoMemory;
                g_adapters.push_back(a);
            }
        }
        ad->Release();
    }
    factory->Release();
}

void ProbeAdapters()
{
    const bool kmt = LoadKmt();
    int amdCount = 0, intelCount = 0;
    for (const Adapter& a : g_adapters) {
        if (a.vendorId == 0x1002) amdCount++;
        if (a.vendorId == 0x8086) intelCount++;
    }
    const bool nvml = LoadNvml();
    // Each vendor library only when that vendor's GPU is present (they are not free to load).
    const bool adlxOk = amdCount > 0 && adlx::Load();
    const bool igclOk = intelCount > 0 && igcl::Load();

    // NVML devices by PCI location, matched to adapters through D3DKMT's adapter address.
    struct NvDev { unsigned bus, device; nvmlDevice_t h; bool used; };
    std::vector<NvDev> nvDevs;
    if (nvml) {
        unsigned int n = 0;
        if (g_nvml.GetCount(&n) == NVML_SUCCESS_) {
            for (unsigned int i = 0; i < n; i++) {
                nvmlDevice_t h = nullptr;
                nvmlPciInfo_t pci = {};
                if (g_nvml.GetHandleByIndex(i, &h) == NVML_SUCCESS_ && g_nvml.GetPciInfo(h, &pci) == NVML_SUCCESS_)
                    nvDevs.push_back({ pci.bus, pci.device, h, false });
            }
        }
    }

    g_state.assign(g_adapters.size(), AdapterState{});
    for (size_t i = 0; i < g_adapters.size(); i++) {
        Adapter& a = g_adapters[i];
        AdapterState& st = g_state[i];

        KmtAdapterAddress addr = {};
        if (kmt) {
            KmtOpenAdapterFromLuid o = {};
            o.AdapterLuid.LowPart = a.luidLow;
            o.AdapterLuid.HighPart = a.luidHigh;
            if (pOpenAdapterFromLuid(&o) >= 0) {
                st.kmt = o.hAdapter;
                const bool haveAddr = KmtQuery(st.kmt, KMTQAITYPE_ADAPTERADDRESS_, &addr, sizeof(addr)) &&
                           addr.BusNumber != 0xFFFFFFFFu;  // virtual adapters report no PCI location
                if (haveAddr) {
                    st.pciKnown = true;
                    st.pciBus = addr.BusNumber; st.pciDev = addr.DeviceNumber; st.pciFn = addr.FunctionNumber;
                }

                KmtAdapterPerfData pd = {};
                st.kmtPerf = KmtQuery(st.kmt, KMTQAITYPE_ADAPTERPERFDATA_, &pd, sizeof(pd));

                for (UINT node = 0; node < 64; node++) {
                    KmtNodeMetadata md = {};
                    md.NodeOrdinalAndAdapterIndex = node;  // physical adapter 0
                    if (!KmtQuery(st.kmt, KMTQAITYPE_NODEMETADATA_, &md, sizeof(md))) break;
                    if (md.EngineType == DXGK_ENGINE_TYPE_3D_) {
                        KmtNodePerfData nd = {};
                        nd.NodeOrdinal = node;
                        if (KmtQuery(st.kmt, KMTQAITYPE_NODEPERFDATA_, &nd, sizeof(nd)) && nd.Frequency > 0)
                            st.node3D = (int)node;
                        break;
                    }
                }
            }
        }

    }

    // Match NVML devices to adapters: first by PCI location, then — for adapters whose
    // location is unknown, and only when unambiguous — by elimination.
    for (size_t i = 0; i < g_adapters.size(); i++) {
        AdapterState& st = g_state[i];
        if (g_adapters[i].vendorId != 0x10DE || !st.pciKnown) continue;
        for (auto& d : nvDevs)
            if (!d.used && d.bus == st.pciBus && d.device == st.pciDev) { d.used = true; st.nvml = d.h; break; }
    }
    for (size_t i = 0; i < g_adapters.size(); i++) {
        AdapterState& st = g_state[i];
        if (g_adapters[i].vendorId != 0x10DE || st.pciKnown || st.nvml) continue;
        bool hasRealTwin = false;  // a location-less twin of a real adapter is dropped below
        for (size_t j = 0; j < g_adapters.size(); j++)
            if (j != i && g_state[j].pciKnown && g_adapters[j].name == g_adapters[i].name) hasRealTwin = true;
        if (hasRealTwin) continue;
        NvDev* only = nullptr;
        int unused = 0;
        for (auto& d : nvDevs) if (!d.used) { unused++; only = &d; }
        if (unused == 1) { only->used = true; st.nvml = only->h; }
    }
    for (size_t i = 0; i < g_adapters.size(); i++) {
        const Adapter& a = g_adapters[i];
        AdapterState& st = g_state[i];
        if (adlxOk && a.vendorId == 0x1002) st.adlx = adlx::FindDevice(a.luidLow, a.luidHigh, amdCount == 1);
        if (igclOk && a.vendorId == 0x8086) st.igcl = igcl::FindDevice(a.luidLow, a.luidHigh);
    }
    for (size_t i = 0; i < g_adapters.size(); i++) {
        const AdapterState& st = g_state[i];
        g_adapters[i].vendorApi = st.nvml ? "NVML" : st.adlx ? "ADLX" : st.igcl ? "IGCL" : "";
        g_adapters[i].hasClock = (st.nvml && g_nvml.GetClockInfo) || adlx::HasClock(st.adlx) ||
                                 igcl::HasClock(st.igcl) || st.node3D >= 0;
    }

    // Drop shadow adapters: virtual display drivers (e.g. Parsec, Moonlight/Sunshine,
    // IddCx) can expose an extra DXGI adapter with the real GPU's name but no PCI location,
    // and a GPU must never be listed twice for the same PCI device.
    std::vector<Adapter>      keptA;
    std::vector<AdapterState> keptS;
    for (size_t i = 0; i < g_adapters.size(); i++) {
        const Adapter& a = g_adapters[i];
        const AdapterState& st = g_state[i];
        bool drop = false;
        for (size_t j = 0; j < g_adapters.size() && !drop; j++) {
            if (j == i) continue;
            const Adapter& b = g_adapters[j];
            const AdapterState& sb = g_state[j];
            if (st.pciKnown && sb.pciKnown && j < i &&
                st.pciBus == sb.pciBus && st.pciDev == sb.pciDev && st.pciFn == sb.pciFn)
                drop = true;  // same physical device seen earlier
            else if (!st.pciKnown && sb.pciKnown && st.kmt && a.vendorId == b.vendorId && a.name == b.name)
                drop = true;  // location-less twin of a real adapter
        }
        if (drop) {
            if (st.kmt && pCloseAdapter) { KmtCloseAdapter c = { st.kmt }; pCloseAdapter(&c); }
            continue;
        }
        keptA.push_back(a);
        keptS.push_back(st);
    }
    g_adapters.swap(keptA);
    g_state.swap(keptS);
}

} // namespace

bool Init()
{
    if (g_running.load()) return !g_adapters.empty();

    EnumerateAdapters();
    if (g_adapters.empty()) return false;
    ProbeAdapters();
    InitPdh();

    g_running.store(true, std::memory_order_release);
    g_thread = std::thread(SamplerLoop);
    return true;
}

void Shutdown()
{
    if (g_running.exchange(false)) {
        { std::lock_guard<std::mutex> lk(g_mutex); g_wake = true; }
        g_cv.notify_all();
        if (g_thread.joinable()) g_thread.join();
    }
    for (auto& st : g_state) {
        if (st.kmt && pCloseAdapter) { KmtCloseAdapter c = { st.kmt }; pCloseAdapter(&c); }
    }
    g_state.clear();
    if (g_pdhQuery) { PdhCloseQuery(g_pdhQuery); g_pdhQuery = nullptr; g_pdhEngine = g_pdhMemory = nullptr; }
    UnloadNvml();
    adlx::Unload();
    igcl::Unload();
    g_adapters.clear();
    g_extraWanted.clear();
    g_extraSamples.clear();
}

const std::vector<Adapter>& Adapters() { return g_adapters; }

void SetActiveAdapter(int index)
{
    if (index >= (int)g_adapters.size()) index = -1;
    g_active.store(index, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        g_sample = Sample{};
        g_wake = true;
    }
    g_cv.notify_all();
}

void SetSampling(bool live, bool wantClock, int intervalMs)
{
    if (live == g_live.load() && wantClock == g_wantClock.load() && intervalMs == g_intervalMs.load()) return;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        g_live.store(live, std::memory_order_release);
        g_wantClock.store(wantClock, std::memory_order_release);
        g_intervalMs.store(intervalMs, std::memory_order_release);
        g_wake = true;
    }
    g_cv.notify_all();
}

Sample GetSample()
{
    std::lock_guard<std::mutex> lk(g_mutex);
    return g_sample;
}

void SetExtraAdapters(const std::vector<int>& indices)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    if (indices == g_extraWanted) return;
    g_extraWanted = indices;
    g_extraSamples.assign(g_adapters.size(), Sample{});
}

Sample GetAdapterSample(int index)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    if (index < 0 || index >= (int)g_extraSamples.size()) return Sample{};
    return g_extraSamples[index];
}

} // namespace gpu
