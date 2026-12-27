// Overlay settings and their config.ini persistence (saved next to FPSHayavite.exe).
#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

#include "core/tray_format.h"

enum SettingsTab {
    SETTINGS_TAB_DISPLAY = 0,
    SETTINGS_TAB_GPU,
    SETTINGS_TAB_FREQUENCY,
    SETTINGS_TAB_APPEARANCE,
    SETTINGS_TAB_COLORS,
    SETTINGS_TAB_TRAY,
    SETTINGS_TAB_TEMPERATURE,
    SETTINGS_TAB_HOTKEYS,
    SETTINGS_TAB_STARTUP,
    SETTINGS_TAB_LANGUAGE,
    SETTINGS_TAB_ABOUT,
    SETTINGS_TAB_COUNT
};

// Layout: 0 = vertical stack, 1 = horizontal compact, 2 = Steam-style performance bar
#define LAYOUT_VERTICAL   0
#define LAYOUT_HORIZONTAL 1
#define LAYOUT_STEAM      2

// Overlay corner / edge (work-area relative). Legacy INI 0..3 remapped on load via positionVer.
#define POS_TOP_LEFT       0
#define POS_TOP_CENTER     1
#define POS_TOP_RIGHT      2
#define POS_BOTTOM_LEFT    3
#define POS_BOTTOM_CENTER  4
#define POS_BOTTOM_RIGHT   5

#define TIME_FORMAT_24H    0
#define TIME_FORMAT_12H    1

// RAM / VRAM text: percent and used / total GB, percent only, or GB only
#define MEM_SHOW_BOTH    0
#define MEM_SHOW_PERCENT 1
#define MEM_SHOW_GB      2

// Overlay font (Windows fonts; OVERLAY_FONT_DEFAULT = the UI font for the current language)
#define OVERLAY_FONT_DEFAULT  0
#define OVERLAY_FONT_COUNT    7

// Text effect drawn under overlay text for readability over bright game scenes
// Tray icon layout: one icon (the app's own) showing one stat with all of them in its tooltip,
// or one icon per stat.
#define TRAY_MODE_COMBINED  0
#define TRAY_MODE_SEPARATE  1

#define TEXT_EFFECT_NONE    0
#define TEXT_EFFECT_SHADOW  1
#define TEXT_EFFECT_OUTLINE 2

// Overlay colours (0xRRGGBB) and the thresholds that pick normal / warning / critical.
struct OverlayTheme {
    uint32_t labelFps = 0xEB8594;  // Steam-style labels
    uint32_t labelCpu = 0xF0E094;
    uint32_t labelGpu = 0x85E6B3;
    uint32_t normal   = 0xB3B3BF;  // values below the warning threshold
    uint32_t good     = 0x2EF073;  // FPS at or above "good"
    uint32_t warn     = 0xFFD926;
    uint32_t critical = 0xFF4D4D;
    uint32_t power    = 0xD9C78C;
    uint32_t fan      = 0x99CCE6;
    uint32_t graph    = 0x54D185;  // clock sparklines and frame time graph
    uint32_t time     = 0x8CA6C7;
    uint32_t process  = 0x6B8C6B;  // tracked process name
    int fpsGood = 60, fpsWarn = 30;              // FPS: >= good normal, >= warn warning
    int loadWarn = 70, loadCritical = 90;        // CPU / GPU / RAM / VRAM %
    int cpuTempWarn = 70, cpuTempCritical = 85;  // °C
    int gpuTempWarn = 70, gpuTempCritical = 85;  // °C
};

#define FREQ_PATH_MAX   260
#define FREQ_SPARK_LEN  48

struct OverlayConfig {
    bool showFPS  = true;
    bool showFrameTime  = false;  // average frame time (ms) of the last ~0.25 s
    bool showLows       = false;  // 1% and 0.1% low FPS
    bool showFrameGraph = false;  // frame time graph
    int  lowsWindowSec  = 30;     // history the lows are computed over (5..120 s)
    int  statsIntervalSec = 1;    // seconds between CPU / GPU / RAM readings (1..10); FPS is always live
    int  lhwmIntervalSec = 1;     // seconds between LibreHardwareMonitor sensor reads (1..10)
    bool showCpuUsage = true;
    bool showCpuTemp = true;
    bool showGpuUsage = true;
    bool showGpuTemp = true;
    bool showVRAM = true;     // GPU VRAM usage
    bool showRAM  = true;
    int  vramDisplay = MEM_SHOW_BOTH;  // MEM_SHOW_*
    int  ramDisplay  = MEM_SHOW_BOTH;
    bool showBattery = false;  // laptops: charge % and AC state
    bool showProcessName = true; // tracked game / process label (all layouts)
    bool showTime = false;
    int  timeFormat = TIME_FORMAT_24H; // TIME_FORMAT_24H or TIME_FORMAT_12H
    bool timeShowSeconds = true;
    int  layoutStyle = LAYOUT_VERTICAL;
    bool useFahrenheit = false; // false = Celsius, true = Fahrenheit
    bool autoStart = false;   // skip config window and start overlay immediately
    int  position = POS_TOP_LEFT; // POS_* constants
    int  opacity  = 85;       // 0..100 % overlay background (all layouts)
    int  textOpacity = 100;   // 20..100 % overlay text alpha
    bool transparentBackground = false; // force background alpha to 0
    int  toggleKey = VK_INSERT;
    int  exitKey   = VK_END;
    int  resetStatsKey = 0;   // clears the 1% / 0.1% lows history (0 = not bound)
    int  settingsKey   = 0;   // overlay -> settings, settings -> start overlay (0 = not bound)
    float customX = -1.0f;    // custom position (-1 = use corner preset)
    float customY = -1.0f;
    int  selectedGpu = 0;     // selected GPU index (0 = first GPU)
    char extraGpus[1024] = "";        // other GPUs shown below the selected one, "|"-separated names
    char selectedGpuName[256] = "";  // selected GPU name (stable across list order changes)
    int  overlayScale = 100;  // 50..200 % UI scale for all layouts
    int  overlayFont = OVERLAY_FONT_DEFAULT;  // index into the overlay font list (ui/theme.cpp)
    int  textEffect = TEXT_EFFECT_NONE;       // TEXT_EFFECT_*
    OverlayTheme theme;

    // Live stat tray icons (Tray Icons page)
    bool trayIcons = false;
    int  trayMode = TRAY_MODE_COMBINED;  // TRAY_MODE_*
    // which stats; default CPU / GPU usage and temperature (order of TrayStat, checked below)
    bool trayStat[TRAY_STAT_COUNT] = { false, true, true, false, false, false, true, true };
    int  trayPrimary = TRAY_CPU_USAGE;   // stat drawn on the combined icon
    bool trayBackground = true;          // dark rounded square behind the number
    bool trayOnly = false;               // start with the overlay hidden (tray icons only)
    bool TrayWants(int stat) const { return trayIcons && stat >= 0 && stat < TRAY_STAT_COUNT && trayStat[stat]; }
    bool showCpuPower = false;
    bool showGpuPower = false;
    bool showCpuFan = false;
    bool showGpuFan = false;
    bool showCpuFreq = false;
    bool showGpuCoreFreq = false;
    char cpuFreqPath[FREQ_PATH_MAX] = "";
    char gpuCoreFreqPath[FREQ_PATH_MAX] = "";
    char language[32] = "en-US";
    int  settingsTab = SETTINGS_TAB_DISPLAY;
    int  settingsWindowH = 0;  // settings window height chosen by the user (0 = default)
};

extern OverlayConfig g_Config;

// config.ini (and the PawnIO reboot sidecar) live next to the executable.
void InitConfigPath();
// Points config.ini and the sidecar at another directory (must end with a path separator).
// Used by the unit tests.
void SetConfigDirectory(const char* dirWithSlash);
const char* ConfigFilePath();

int   ReadIniInt(const char* section, const char* key, int defaultVal);
float ReadIniFloat(const char* section, const char* key, float defaultVal);
void  WriteIniInt(const char* section, const char* key, int value);
void  WriteIniFloat(const char* section, const char* key, float value);
void  ReadIniStr(const char* section, const char* key, char* out, size_t cap);
void  WriteIniStr(const char* section, const char* key, const char* value);

// PawnIO reboot gate — sidecar state file (see app/pawnio.cpp).
bool WritePawnIORebootPendingStateFile(const char* hex16);
bool ReadPawnIORebootPendingStateFile(char* hexOut, size_t cap);
void DeletePawnIORebootPendingStateFile();

void LoadConfig(OverlayConfig& cfg);
void SaveConfig(const OverlayConfig& cfg);

bool HasWelcomeBeenShown();
void MarkWelcomeShown();

static_assert(TRAY_CPU_USAGE == 1 && TRAY_CPU_TEMP == 2 && TRAY_GPU_USAGE == 6 && TRAY_GPU_TEMP == 7,
              "OverlayConfig::trayStat defaults assume this TrayStat order");