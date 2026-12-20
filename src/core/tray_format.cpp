#include "core/tray_format.h"

#include <cmath>
#include <cstdio>

namespace {

struct StatInfo { const char* name; const char* key; const char* group; };

const StatInfo kStats[TRAY_STAT_COUNT] = {
    { "FPS",              "fps",      "FPS" },
    { "CPU usage",        "cpuUsage", "CPU" },
    { "CPU temperature",  "cpuTemp",  "CPU" },
    { "CPU power",        "cpuPower", "CPU" },
    { "CPU clock",        "cpuClock", "CPU" },
    { "CPU fan",          "cpuFan",   "CPU" },
    { "GPU usage",        "gpuUsage", "GPU" },
    { "GPU temperature",  "gpuTemp",  "GPU" },
    { "GPU power",        "gpuPower", "GPU" },
    { "GPU clock",        "gpuClock", "GPU" },
    { "GPU fan",          "gpuFan",   "GPU" },
    { "VRAM usage",       "vram",     "VRAM" },
    { "RAM usage",        "ram",      "RAM" },
    { "Battery",          "battery",  "Battery" },
};

bool Valid(int stat) { return stat >= 0 && stat < TRAY_STAT_COUNT; }

bool IsClock(int s) { return s == TRAY_CPU_CLOCK || s == TRAY_GPU_CLOCK; }
bool IsFan(int s)   { return s == TRAY_CPU_FAN || s == TRAY_GPU_FAN; }
bool IsTemp(int s)  { return s == TRAY_CPU_TEMP || s == TRAY_GPU_TEMP; }
bool IsPower(int s) { return s == TRAY_CPU_POWER || s == TRAY_GPU_POWER; }

} // namespace

const char* TrayStatName(int stat)   { return Valid(stat) ? kStats[stat].name : ""; }
const char* TrayStatIniKey(int stat) { return Valid(stat) ? kStats[stat].key : ""; }
const char* TrayStatGroup(int stat)  { return Valid(stat) ? kStats[stat].group : ""; }

void FormatTrayIconText(int stat, float value, char* out, size_t outLen)
{
    if (!out || outLen == 0) return;
    if (!Valid(stat) || value < 0.f || !std::isfinite(value)) {
        snprintf(out, outLen, "--");
        return;
    }
    if (IsClock(stat)) {
        // MHz -> GHz with one decimal: "4.6" (a 4-digit MHz value would not fit)
        snprintf(out, outLen, "%.1f", value / 1000.f);
    } else if (IsFan(stat) && value >= 999.5f) {
        // "1.2k" up to 9.9k, then "12k"
        const float k = value / 1000.f;
        if (k < 9.95f) snprintf(out, outLen, "%.1fk", k);
        else           snprintf(out, outLen, "%.0fk", k);
    } else {
        float v = std::round(value);
        if (v > 9999.f) v = 9999.f;
        snprintf(out, outLen, "%.0f", v);
    }
}

void FormatTrayTooltipValue(int stat, float value, bool fahrenheit, char* out, size_t outLen)
{
    if (!out || outLen == 0) return;
    if (!Valid(stat) || value < 0.f || !std::isfinite(value)) {
        snprintf(out, outLen, "N/A");
        return;
    }
    if (IsTemp(stat))                         snprintf(out, outLen, "%.0f\xC2\xB0%s", value, fahrenheit ? "F" : "C");
    else if (IsClock(stat))                   snprintf(out, outLen, "%.2f GHz", value / 1000.f);
    else if (IsFan(stat))                     snprintf(out, outLen, "%.0f RPM", value);
    else if (IsPower(stat))                   snprintf(out, outLen, "%.0f W", value);
    else if (stat == TRAY_FPS)                snprintf(out, outLen, "%.0f FPS", value);
    else                                      snprintf(out, outLen, "%.0f%%", value);  // usage, VRAM, RAM, battery
}

void FormatTrayMemoryGB(float usedGB, float totalGB, char* out, size_t outLen)
{
    if (!out || outLen == 0) return;
    if (!(totalGB > 0.f) || usedGB < 0.f || !std::isfinite(usedGB) || !std::isfinite(totalGB)) {
        out[0] = '\0';
        return;
    }
    // Whole totals (8 GB cards, 32 GB kits) without a pointless ".0"; RAM usually reports 15.9.
    const bool wholeTotal = std::fabs(totalGB - std::round(totalGB)) < 0.05f;
    snprintf(out, outLen, wholeTotal ? "%.1f / %.0f GB" : "%.1f / %.1f GB", usedGB, totalGB);
}
