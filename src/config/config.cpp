#include "config/config.h"

#include "core/format.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

OverlayConfig g_Config;

// ═══════════════════════════════════════════════════════════════════════════
// Configuration file (INI) - saved next to FPSHayavite.exe
// ═══════════════════════════════════════════════════════════════════════════
static char g_configPath[MAX_PATH] = "";
// Written when PawnIO_setup succeeds; survives config.ini being rewritten or stripped.
static char g_pawnioRebootStatePath[MAX_PATH] = "";

void InitConfigPath()
{
    if (g_configPath[0] != '\0') return; // already initialized
    
    // Get the directory where the executable is located
    char exePath[MAX_PATH];
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    
    // Remove the executable name to get the directory
    char* lastSlash = strrchr(exePath, '\\');
    if (lastSlash) *(lastSlash + 1) = '\0';
    
    // Append the config filename
    snprintf(g_configPath, MAX_PATH, "%sconfig.ini", exePath);
    snprintf(g_pawnioRebootStatePath, MAX_PATH, "%sfpsoverlay-pawnio-reboot.state", exePath);
}

void SetConfigDirectory(const char* dirWithSlash)
{
    snprintf(g_configPath, MAX_PATH, "%sconfig.ini", dirWithSlash);
    snprintf(g_pawnioRebootStatePath, MAX_PATH, "%sfpsoverlay-pawnio-reboot.state", dirWithSlash);
}

const char* ConfigFilePath()
{
    InitConfigPath();
    return g_configPath;
}

int ReadIniInt(const char* section, const char* key, int defaultVal)
{
    return GetPrivateProfileIntA(section, key, defaultVal, g_configPath);
}

float ReadIniFloat(const char* section, const char* key, float defaultVal)
{
    char buf[32];
    GetPrivateProfileStringA(section, key, "", buf, sizeof(buf), g_configPath);
    if (buf[0] == '\0') return defaultVal;
    return (float)atof(buf);
}

void WriteIniInt(const char* section, const char* key, int value)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", value);
    WritePrivateProfileStringA(section, key, buf, g_configPath);
}

void WriteIniFloat(const char* section, const char* key, float value)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%.2f", value);
    WritePrivateProfileStringA(section, key, buf, g_configPath);
}

void ReadIniStr(const char* section, const char* key, char* out, size_t cap)
{
    if (!cap) return;
    GetPrivateProfileStringA(section, key, "", out, (DWORD)cap, g_configPath);
    out[cap - 1] = '\0';
}

void WriteIniStr(const char* section, const char* key, const char* value)
{
    WritePrivateProfileStringA(section, key, value ? value : "", g_configPath);
}

// PawnIO reboot gate — sidecar state (see CommitPawnIORebootPending / CheckPawnIORebootGateOrExit).
bool WritePawnIORebootPendingStateFile(const char* hex16)
{
    if (!hex16 || strlen(hex16) != 16) return false;
    InitConfigPath();
    char line[96];
    snprintf(line, sizeof(line), "FPSOVERLAY_PAWNIO_REBOOT 1 %s\n", hex16);
    const DWORD flags = FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH;
    HANDLE h = CreateFileA(g_pawnioRebootStatePath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           flags, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const size_t n = strlen(line);
    const BOOL ok = WriteFile(h, line, (DWORD)n, &written, nullptr) && written == (DWORD)n;
    FlushFileBuffers(h);
    CloseHandle(h);
    return ok != FALSE;
}

bool ReadPawnIORebootPendingStateFile(char* hexOut, size_t cap)
{
    if (!hexOut || cap < 17) return false;
    hexOut[0] = '\0';
    InitConfigPath();
    HANDLE h = CreateFileA(g_pawnioRebootStatePath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    char buf[256] = {};
    DWORD rd = 0;
    const BOOL ok = ReadFile(h, buf, sizeof(buf) - 1, &rd, nullptr);
    CloseHandle(h);
    if (!ok || rd == 0) return false;
    buf[rd] = '\0';
    int ver = 0;
    char hexBuf[24] = {};
    if (sscanf_s(buf, "FPSOVERLAY_PAWNIO_REBOOT %d %23s", &ver, hexBuf, (unsigned)sizeof(hexBuf)) < 2 || ver != 1)
        return false;
    if (strlen(hexBuf) != 16) return false;
    unsigned long long v = 0;
    if (sscanf_s(hexBuf, "%llx", &v) != 1) return false;
    (void)v;
    snprintf(hexOut, cap, "%s", hexBuf);
    return true;
}

void DeletePawnIORebootPendingStateFile()
{
    InitConfigPath();
    DeleteFileA(g_pawnioRebootStatePath);
}

// [Colors] keys of OverlayTheme, stored as "#RRGGBB".
struct ThemeColorKey { const char* key; uint32_t OverlayTheme::*field; };
static const ThemeColorKey kThemeColors[] = {
    { "labelFps", &OverlayTheme::labelFps }, { "labelCpu", &OverlayTheme::labelCpu },
    { "labelGpu", &OverlayTheme::labelGpu }, { "normal", &OverlayTheme::normal },
    { "good", &OverlayTheme::good },         { "warning", &OverlayTheme::warn },
    { "critical", &OverlayTheme::critical }, { "power", &OverlayTheme::power },
    { "fan", &OverlayTheme::fan },           { "graph", &OverlayTheme::graph },
    { "time", &OverlayTheme::time },         { "process", &OverlayTheme::process },
};
struct ThemeIntKey { const char* key; int OverlayTheme::*field; int lo, hi; };
static const ThemeIntKey kThemeThresholds[] = {
    { "fpsGood", &OverlayTheme::fpsGood, 1, 1000 },           { "fpsWarn", &OverlayTheme::fpsWarn, 1, 1000 },
    { "loadWarn", &OverlayTheme::loadWarn, 1, 100 },          { "loadCritical", &OverlayTheme::loadCritical, 1, 100 },
    { "cpuTempWarn", &OverlayTheme::cpuTempWarn, 20, 120 },   { "cpuTempCritical", &OverlayTheme::cpuTempCritical, 20, 120 },
    { "gpuTempWarn", &OverlayTheme::gpuTempWarn, 20, 120 },   { "gpuTempCritical", &OverlayTheme::gpuTempCritical, 20, 120 },
};

static void LoadTheme(OverlayTheme& t)
{
    for (const auto& k : kThemeColors) {
        char buf[32] = {};
        ReadIniStr("Colors", k.key, buf, sizeof(buf));
        ParseHexColor(buf, &(t.*k.field));  // keeps the default when missing or malformed
    }
    for (const auto& k : kThemeThresholds) {
        int v = ReadIniInt("Thresholds", k.key, t.*k.field);
        if (v < k.lo) v = k.lo;
        if (v > k.hi) v = k.hi;
        t.*k.field = v;
    }
    // A warning threshold past its critical one would never show the warning colour.
    if (t.fpsWarn > t.fpsGood) t.fpsWarn = t.fpsGood;
    if (t.loadWarn > t.loadCritical) t.loadWarn = t.loadCritical;
    if (t.cpuTempWarn > t.cpuTempCritical) t.cpuTempWarn = t.cpuTempCritical;
    if (t.gpuTempWarn > t.gpuTempCritical) t.gpuTempWarn = t.gpuTempCritical;
}

static void SaveTheme(const OverlayTheme& t)
{
    for (const auto& k : kThemeColors) {
        char buf[16];
        FormatHexColor(t.*k.field, buf, sizeof(buf));
        WriteIniStr("Colors", k.key, buf);
    }
    for (const auto& k : kThemeThresholds)
        WriteIniInt("Thresholds", k.key, t.*k.field);
}

void LoadConfig(OverlayConfig& cfg)
{
    InitConfigPath();
    
    // Check if config file exists
    DWORD attrib = GetFileAttributesA(g_configPath);
    if (attrib == INVALID_FILE_ATTRIBUTES) {
        // No config file, use defaults
        return;
    }
    
    // Display settings
    cfg.showFPS       = ReadIniInt("Display", "showFPS", 1) != 0;
    cfg.showFrameTime  = ReadIniInt("FPS", "showFrameTime", 0) != 0;
    cfg.showLows       = ReadIniInt("FPS", "showLows", 0) != 0;
    cfg.showFrameGraph = ReadIniInt("FPS", "showFrameGraph", 0) != 0;
    cfg.lowsWindowSec  = ReadIniInt("FPS", "lowsWindowSec", 30);
    cfg.statsIntervalSec = ReadIniInt("Display", "statsIntervalSec", 1);
    cfg.lhwmIntervalSec  = ReadIniInt("Display", "lhwmIntervalSec", 1);
    {
        const int legacyCpu = ReadIniInt("Display", "showCPU", 1);
        int cu = ReadIniInt("Display", "showCpuUsage", -1);
        if (cu < 0) cu = legacyCpu;
        cfg.showCpuUsage = cu != 0;
        int ct = ReadIniInt("Display", "showCpuTemp", -1);
        if (ct < 0) ct = legacyCpu;
        cfg.showCpuTemp = ct != 0;
        const int legacyGpu = ReadIniInt("Display", "showGPU", 1);
        int gu = ReadIniInt("Display", "showGpuUsage", -1);
        if (gu < 0) gu = legacyGpu;
        cfg.showGpuUsage = gu != 0;
        int gt = ReadIniInt("Display", "showGpuTemp", -1);
        if (gt < 0) gt = legacyGpu;
        cfg.showGpuTemp = gt != 0;
    }
    cfg.showVRAM      = ReadIniInt("Display", "showVRAM", 1) != 0;
    cfg.showRAM       = ReadIniInt("Display", "showRAM", 1) != 0;
    cfg.vramDisplay   = ReadIniInt("Display", "vramDisplay", MEM_SHOW_BOTH);
    cfg.ramDisplay    = ReadIniInt("Display", "ramDisplay", MEM_SHOW_BOTH);
    cfg.showBattery   = ReadIniInt("Display", "showBattery", 0) != 0;
    cfg.showProcessName = ReadIniInt("Display", "showProcessName", 1) != 0;
    cfg.showTime        = ReadIniInt("Display", "showTime", 0) != 0;
    cfg.timeFormat      = ReadIniInt("Display", "timeFormat", TIME_FORMAT_24H);
    cfg.timeShowSeconds = ReadIniInt("Display", "timeShowSeconds", 1) != 0;

    cfg.showCpuPower    = ReadIniInt("Display", "showCpuPower", 0) != 0;
    cfg.showGpuPower    = ReadIniInt("Display", "showGpuPower", 0) != 0;
    cfg.showCpuFan      = ReadIniInt("Display", "showCpuFan", 0) != 0;
    cfg.showGpuFan      = ReadIniInt("Display", "showGpuFan", 0) != 0;
    cfg.showCpuFreq     = ReadIniInt("Frequency", "showCpuFreq", 0) != 0;
    cfg.showGpuCoreFreq = ReadIniInt("Frequency", "showGpuCoreFreq", 0) != 0;
    ReadIniStr("Frequency", "cpuFreqPath", cfg.cpuFreqPath, sizeof(cfg.cpuFreqPath));
    ReadIniStr("Frequency", "gpuCoreFreqPath", cfg.gpuCoreFreqPath, sizeof(cfg.gpuCoreFreqPath));
    
    // Layout settings (migrate old horizontal=1 -> layoutStyle=1)
    {
        int ls = ReadIniInt("Layout", "layoutStyle", -1);
        if (ls < 0)
            ls = ReadIniInt("Layout", "horizontal", 0) ? LAYOUT_HORIZONTAL : LAYOUT_VERTICAL;
        if (ls < LAYOUT_VERTICAL || ls > LAYOUT_STEAM)
            ls = LAYOUT_VERTICAL;
        cfg.layoutStyle = ls;
    }
    cfg.useFahrenheit = ReadIniInt("Layout", "useFahrenheit", 0) != 0;
    cfg.autoStart     = ReadIniInt("Layout", "autoStart", 0) != 0;
    {
        const int posVer = ReadIniInt("Layout", "positionVer", 0);
        int pos = ReadIniInt("Layout", "position", 0);
        if (posVer < 2) {
            // Legacy: TL=0, TR=1, BL=2, BR=3  ->  new POS_* grid
            static const int kLegacyToPos[] = { POS_TOP_LEFT, POS_TOP_RIGHT, POS_BOTTOM_LEFT, POS_BOTTOM_RIGHT };
            if (pos >= 0 && pos <= 3)
                pos = kLegacyToPos[pos];
            WriteIniInt("Layout", "positionVer", 2);
            WriteIniInt("Layout", "position", pos);
        }
        cfg.position = pos;
    }
    cfg.opacity       = ReadIniInt("Layout", "opacity", 85);
    cfg.textOpacity   = ReadIniInt("Layout", "textOpacity", 100);
    cfg.transparentBackground = ReadIniInt("Layout", "transparentBackground", 0) != 0;
    cfg.customX       = ReadIniFloat("Layout", "customX", -1.0f);
    cfg.customY       = ReadIniFloat("Layout", "customY", -1.0f);
    {
        int sc = ReadIniInt("Layout", "overlayScale", -1);
        if (sc < 0)
            sc = ReadIniInt("Layout", "steamBarScale", 100);
        cfg.overlayScale = sc;
    }

    cfg.overlayFont = ReadIniInt("Font", "overlayFont", OVERLAY_FONT_DEFAULT);
    cfg.textEffect  = ReadIniInt("Font", "textEffect", TEXT_EFFECT_NONE);
    LoadTheme(cfg.theme);

    cfg.trayIcons = ReadIniInt("Tray", "enabled", 0) != 0;
    cfg.trayMode  = ReadIniInt("Tray", "mode", TRAY_MODE_COMBINED);
    if (cfg.trayMode != TRAY_MODE_SEPARATE) cfg.trayMode = TRAY_MODE_COMBINED;
    for (int i = 0; i < TRAY_STAT_COUNT; i++)
        cfg.trayStat[i] = ReadIniInt("Tray", TrayStatIniKey(i), cfg.trayStat[i] ? 1 : 0) != 0;
    cfg.trayPrimary = ReadIniInt("Tray", "primary", TRAY_CPU_USAGE);
    if (cfg.trayPrimary < 0 || cfg.trayPrimary >= TRAY_STAT_COUNT) cfg.trayPrimary = TRAY_CPU_USAGE;
    cfg.trayBackground = ReadIniInt("Tray", "background", 1) != 0;
    cfg.trayOnly       = ReadIniInt("Tray", "trayOnly", 0) != 0;

    ReadIniStr("App", "language", cfg.language, sizeof(cfg.language));
    if (cfg.language[0] == '\0')
        snprintf(cfg.language, sizeof(cfg.language), "en-US");
    cfg.settingsTab = ReadIniInt("App", "settingsTab", SETTINGS_TAB_DISPLAY);
    cfg.settingsWindowH = ReadIniInt("App", "settingsWindowH", 0);
    
    // Hotkeys
    cfg.toggleKey     = ReadIniInt("Hotkeys", "toggleKey", VK_INSERT);
    cfg.exitKey       = ReadIniInt("Hotkeys", "exitKey", VK_END);
    cfg.resetStatsKey = ReadIniInt("Hotkeys", "resetStatsKey", 0);
    cfg.settingsKey   = ReadIniInt("Hotkeys", "settingsKey", 0);
    
    // GPU selection
    cfg.selectedGpu   = ReadIniInt("GPU", "selectedGpu", 0);
    ReadIniStr("GPU", "selectedGpuName", cfg.selectedGpuName, sizeof(cfg.selectedGpuName));
    ReadIniStr("GPU", "extraGpus", cfg.extraGpus, sizeof(cfg.extraGpus));

    // Clamp values to valid ranges
    if (cfg.position < POS_TOP_LEFT || cfg.position > POS_BOTTOM_RIGHT) cfg.position = POS_TOP_LEFT;
    if (cfg.opacity < 0) cfg.opacity = 0;
    if (cfg.opacity > 100) cfg.opacity = 100;
    if (cfg.textOpacity < 20) cfg.textOpacity = 20;
    if (cfg.textOpacity > 100) cfg.textOpacity = 100;
    if (cfg.selectedGpu < 0) cfg.selectedGpu = 0;
    if (cfg.layoutStyle < LAYOUT_VERTICAL || cfg.layoutStyle > LAYOUT_STEAM)
        cfg.layoutStyle = LAYOUT_VERTICAL;
    if (cfg.overlayScale < 50) cfg.overlayScale = 50;
    if (cfg.overlayScale > 200) cfg.overlayScale = 200;
    if (cfg.timeFormat != TIME_FORMAT_24H && cfg.timeFormat != TIME_FORMAT_12H)
        cfg.timeFormat = TIME_FORMAT_24H;
    if (cfg.settingsTab < 0 || cfg.settingsTab >= SETTINGS_TAB_COUNT)
        cfg.settingsTab = SETTINGS_TAB_DISPLAY;
    if (cfg.vramDisplay < MEM_SHOW_BOTH || cfg.vramDisplay > MEM_SHOW_GB) cfg.vramDisplay = MEM_SHOW_BOTH;
    if (cfg.ramDisplay < MEM_SHOW_BOTH || cfg.ramDisplay > MEM_SHOW_GB) cfg.ramDisplay = MEM_SHOW_BOTH;
    if (cfg.settingsWindowH < 0 || cfg.settingsWindowH > 20000) cfg.settingsWindowH = 0;
    if (cfg.overlayFont < 0 || cfg.overlayFont >= OVERLAY_FONT_COUNT) cfg.overlayFont = OVERLAY_FONT_DEFAULT;
    if (cfg.textEffect < TEXT_EFFECT_NONE || cfg.textEffect > TEXT_EFFECT_OUTLINE) cfg.textEffect = TEXT_EFFECT_NONE;
    if (cfg.lowsWindowSec < 5) cfg.lowsWindowSec = 5;
    if (cfg.lowsWindowSec > 120) cfg.lowsWindowSec = 120;
    if (cfg.statsIntervalSec < 1) cfg.statsIntervalSec = 1;
    if (cfg.statsIntervalSec > 10) cfg.statsIntervalSec = 10;
    if (cfg.lhwmIntervalSec < 1) cfg.lhwmIntervalSec = 1;
    if (cfg.lhwmIntervalSec > 10) cfg.lhwmIntervalSec = 10;
    if (cfg.resetStatsKey < 0 || cfg.resetStatsKey > 255) cfg.resetStatsKey = 0;
    if (cfg.settingsKey < 0 || cfg.settingsKey > 255) cfg.settingsKey = 0;
}

// Check if welcome message has been shown (separate from config)
bool HasWelcomeBeenShown()
{
    InitConfigPath();
    return ReadIniInt("App", "welcomeShown", 0) != 0;
}

void MarkWelcomeShown()
{
    InitConfigPath();
    WriteIniInt("App", "welcomeShown", 1);
}


void SaveConfig(const OverlayConfig& cfg)
{
    InitConfigPath();

    int pawnioRb = ReadIniInt("App", "PawnIORequiresReboot", 0);
    char pawnioHex[48] = {};
    ReadIniStr("App", "PawnIOInstallUtcHex", pawnioHex, sizeof(pawnioHex));
    char sidecarHex[48] = {};
    if (ReadPawnIORebootPendingStateFile(sidecarHex, sizeof(sidecarHex))) {
        pawnioRb = 1;
        snprintf(pawnioHex, sizeof(pawnioHex), "%s", sidecarHex);
    }

    // Display settings
    WriteIniInt("Display", "showFPS", cfg.showFPS ? 1 : 0);
    WriteIniInt("FPS", "showFrameTime", cfg.showFrameTime ? 1 : 0);
    WriteIniInt("FPS", "showLows", cfg.showLows ? 1 : 0);
    WriteIniInt("FPS", "showFrameGraph", cfg.showFrameGraph ? 1 : 0);
    WriteIniInt("FPS", "lowsWindowSec", cfg.lowsWindowSec);
    WriteIniInt("Display", "statsIntervalSec", cfg.statsIntervalSec);
    WriteIniInt("Display", "lhwmIntervalSec", cfg.lhwmIntervalSec);
    WriteIniInt("Display", "showCpuUsage", cfg.showCpuUsage ? 1 : 0);
    WriteIniInt("Display", "showCpuTemp", cfg.showCpuTemp ? 1 : 0);
    WriteIniInt("Display", "showGpuUsage", cfg.showGpuUsage ? 1 : 0);
    WriteIniInt("Display", "showGpuTemp", cfg.showGpuTemp ? 1 : 0);
    // Legacy combined flags (older builds / hand-edited inis)
    WriteIniInt("Display", "showCPU", (cfg.showCpuUsage || cfg.showCpuTemp) ? 1 : 0);
    WriteIniInt("Display", "showGPU", (cfg.showGpuUsage || cfg.showGpuTemp) ? 1 : 0);
    WriteIniInt("Display", "showVRAM", cfg.showVRAM ? 1 : 0);
    WriteIniInt("Display", "showRAM", cfg.showRAM ? 1 : 0);
    WriteIniInt("Display", "vramDisplay", cfg.vramDisplay);
    WriteIniInt("Display", "ramDisplay", cfg.ramDisplay);
    WriteIniInt("Display", "showBattery", cfg.showBattery ? 1 : 0);
    WriteIniInt("Display", "showProcessName", cfg.showProcessName ? 1 : 0);
    WriteIniInt("Display", "showTime", cfg.showTime ? 1 : 0);
    WriteIniInt("Display", "timeFormat", cfg.timeFormat);
    WriteIniInt("Display", "timeShowSeconds", cfg.timeShowSeconds ? 1 : 0);
    WriteIniInt("Display", "showCpuPower", cfg.showCpuPower ? 1 : 0);
    WriteIniInt("Display", "showGpuPower", cfg.showGpuPower ? 1 : 0);
    WriteIniInt("Display", "showCpuFan", cfg.showCpuFan ? 1 : 0);
    WriteIniInt("Display", "showGpuFan", cfg.showGpuFan ? 1 : 0);

    WriteIniInt("Frequency", "showCpuFreq", cfg.showCpuFreq ? 1 : 0);
    WriteIniInt("Frequency", "showGpuCoreFreq", cfg.showGpuCoreFreq ? 1 : 0);
    WriteIniStr("Frequency", "cpuFreqPath", cfg.cpuFreqPath);
    WriteIniStr("Frequency", "gpuCoreFreqPath", cfg.gpuCoreFreqPath);
    
    // Layout settings
    WriteIniInt("Layout", "layoutStyle", cfg.layoutStyle);
    WriteIniInt("Layout", "horizontal", cfg.layoutStyle == LAYOUT_HORIZONTAL ? 1 : 0);
    WriteIniInt("Layout", "useFahrenheit", cfg.useFahrenheit ? 1 : 0);
    WriteIniInt("Layout", "autoStart", cfg.autoStart ? 1 : 0);
    WriteIniInt("Layout", "position", cfg.position);
    WriteIniInt("Layout", "positionVer", 2);
    WriteIniInt("Layout", "opacity", cfg.opacity);
    WriteIniInt("Layout", "textOpacity", cfg.textOpacity);
    WriteIniInt("Layout", "transparentBackground", cfg.transparentBackground ? 1 : 0);
    WriteIniFloat("Layout", "customX", cfg.customX);
    WriteIniFloat("Layout", "customY", cfg.customY);
    WriteIniInt("Layout", "overlayScale", cfg.overlayScale);
    WriteIniInt("Font", "overlayFont", cfg.overlayFont);
    WriteIniInt("Font", "textEffect", cfg.textEffect);
    SaveTheme(cfg.theme);
    WriteIniInt("Tray", "enabled", cfg.trayIcons ? 1 : 0);
    WriteIniInt("Tray", "mode", cfg.trayMode);
    for (int i = 0; i < TRAY_STAT_COUNT; i++)
        WriteIniInt("Tray", TrayStatIniKey(i), cfg.trayStat[i] ? 1 : 0);
    WriteIniInt("Tray", "primary", cfg.trayPrimary);
    WriteIniInt("Tray", "background", cfg.trayBackground ? 1 : 0);
    WriteIniInt("Tray", "trayOnly", cfg.trayOnly ? 1 : 0);
    
    // Hotkeys
    WriteIniInt("Hotkeys", "toggleKey", cfg.toggleKey);
    WriteIniInt("Hotkeys", "exitKey", cfg.exitKey);
    WriteIniInt("Hotkeys", "resetStatsKey", cfg.resetStatsKey);
    WriteIniInt("Hotkeys", "settingsKey", cfg.settingsKey);
    
    // GPU selection
    WriteIniInt("GPU", "selectedGpu", cfg.selectedGpu);
    WriteIniStr("GPU", "selectedGpuName", cfg.selectedGpuName);
    WriteIniStr("GPU", "extraGpus", cfg.extraGpus);

    WriteIniStr("App", "language", cfg.language);
    WriteIniInt("App", "settingsTab", cfg.settingsTab);
    WriteIniInt("App", "settingsWindowH", cfg.settingsWindowH);

    if (pawnioRb != 0) {
        WriteIniInt("App", "PawnIORequiresReboot", 1);
        if (pawnioHex[0] != '\0')
            WriteIniStr("App", "PawnIOInstallUtcHex", pawnioHex);
    }
}
