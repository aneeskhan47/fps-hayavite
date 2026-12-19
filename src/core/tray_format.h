// Stats that can be shown as live tray icons, and how their values are written: a short text
// that fits in a 16 px icon, and a fuller one for the tooltip.
#pragma once

#include <cstddef>

enum TrayStat {
    TRAY_FPS = 0,
    TRAY_CPU_USAGE,
    TRAY_CPU_TEMP,
    TRAY_CPU_POWER,
    TRAY_CPU_CLOCK,
    TRAY_CPU_FAN,
    TRAY_GPU_USAGE,
    TRAY_GPU_TEMP,
    TRAY_GPU_POWER,
    TRAY_GPU_CLOCK,
    TRAY_GPU_FAN,
    TRAY_VRAM,
    TRAY_RAM,
    TRAY_BATTERY,
    TRAY_STAT_COUNT
};

const char* TrayStatName(int stat);    // settings / tooltip label, e.g. "CPU temperature" (English key)
const char* TrayStatIniKey(int stat);  // [Tray] key, e.g. "cpuTemp"
const char* TrayStatGroup(int stat);   // combined tooltip line: "FPS", "CPU", "GPU", "VRAM", "RAM", "Battery"

// Text drawn inside the icon: at most 4 characters, no unit ("45", "62", "4.6" GHz, "1.2k" RPM).
// value < 0 means unavailable and gives "--". Temperatures are passed already converted.
void FormatTrayIconText(int stat, float value, char* out, size_t outLen);

// Tooltip value with unit: "45%", "62°C" / "144°F", "4.62 GHz", "1250 RPM", "65 W", "144 FPS",
// "N/A" when unavailable. UTF-8.
void FormatTrayTooltipValue(int stat, float value, bool fahrenheit, char* out, size_t outLen);

// Memory amount for the VRAM / RAM tooltips: "1.0 / 8 GB", "7.3 / 15.9 GB"; empty when unknown.
void FormatTrayMemoryGB(float usedGB, float totalGB, char* out, size_t outLen);
