#include "stats/cpu_usage.h"

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#pragma comment(lib, "pdh.lib")

// Fallback: classic "% Processor Time" from GetSystemTimes (idle vs busy ticks).
static float GetCpuUsageSystemTimes();

// Primary: PDH "% Processor Utility" — the counter Task Manager uses on Windows 10/11.
// Unlike "% Processor Time" it accounts for frequency scaling (turbo / power saving),
// so the value matches what users see in Task Manager. It can exceed 100% under turbo;
// Task Manager clamps to 100, and so do we. English counter path keeps it locale-independent.
static PDH_HQUERY   g_cpuPdhQuery   = nullptr;
static PDH_HCOUNTER g_cpuPdhCounter = nullptr;
static bool         g_cpuPdhFailed  = false;

float GetCpuUsage()
{
    // Always advance the GetSystemTimes baseline so the fallback stays valid if PDH fails later.
    float fallback = GetCpuUsageSystemTimes();
    if (g_cpuPdhFailed) return fallback;

    if (!g_cpuPdhQuery) {
        if (PdhOpenQueryW(nullptr, 0, &g_cpuPdhQuery) != ERROR_SUCCESS) {
            g_cpuPdhQuery = nullptr;
            g_cpuPdhFailed = true;
            return fallback;
        }
        if (PdhAddEnglishCounterW(g_cpuPdhQuery, L"\\Processor Information(_Total)\\% Processor Utility",
                                  0, &g_cpuPdhCounter) != ERROR_SUCCESS) {
            PdhCloseQuery(g_cpuPdhQuery);
            g_cpuPdhQuery = nullptr;
            g_cpuPdhFailed = true;   // e.g. Windows 7/8 without the Utility counter
            return fallback;
        }
        PdhCollectQueryData(g_cpuPdhQuery);  // first sample: rate counters need two
        return fallback;
    }

    if (PdhCollectQueryData(g_cpuPdhQuery) != ERROR_SUCCESS) return fallback;
    PDH_FMT_COUNTERVALUE v = {};
    if (PdhGetFormattedCounterValue(g_cpuPdhCounter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &v) != ERROR_SUCCESS ||
        (v.CStatus != PDH_CSTATUS_VALID_DATA && v.CStatus != PDH_CSTATUS_NEW_DATA))
        return fallback;
    double pct = v.doubleValue;
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    return (float)pct;
}

void ShutdownCpuUsage()
{
    if (g_cpuPdhQuery) { PdhCloseQuery(g_cpuPdhQuery); g_cpuPdhQuery = nullptr; }
}

static float GetCpuUsageSystemTimes()
{
    static ULARGE_INTEGER sI = {}, sK = {}, sU = {};
    FILETIME fi, fk, fu;
    if (!GetSystemTimes(&fi, &fk, &fu)) return 0;

    ULARGE_INTEGER i,k,u;
    i.LowPart = fi.dwLowDateTime; i.HighPart = fi.dwHighDateTime;
    k.LowPart = fk.dwLowDateTime; k.HighPart = fk.dwHighDateTime;
    u.LowPart = fu.dwLowDateTime; u.HighPart = fu.dwHighDateTime;

    ULONGLONG di = i.QuadPart - sI.QuadPart;
    ULONGLONG dk = k.QuadPart - sK.QuadPart;
    ULONGLONG du = u.QuadPart - sU.QuadPart;
    sI = i; sK = k; sU = u;

    ULONGLONG total = dk + du;
    return total ? (1.0f - (float)di / (float)total) * 100.0f : 0.0f;
}
