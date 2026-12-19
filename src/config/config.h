// Overlay settings and their config.ini persistence (saved next to overlay.exe).
#pragma once

#include <windows.h>
#include <cstddef>

enum SettingsTab {
    SETTINGS_TAB_DISPLAY = 0,
    SETTINGS_TAB_GPU,
    SETTINGS_TAB_FREQUENCY,
    SETTINGS_TAB_APPEARANCE,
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

#define FREQ_PATH_MAX   260
#define FREQ_SPARK_LEN  48

struct OverlayConfig {
    bool showFPS  = true;
    bool showFrameTime  = false;  // average frame time (ms) of the last ~0.25 s
    bool showLows       = false;  // 1% and 0.1% low FPS
    bool showFrameGraph = false;  // frame time graph
    int  lowsWindowSec  = 30;     // history the lows are computed over (5..120 s)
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
    float customX = -1.0f;    // custom position (-1 = use corner preset)
    float customY = -1.0f;
    int  selectedGpu = 0;     // selected GPU index (0 = first GPU)
    char selectedGpuName[256] = "";  // selected GPU name (stable across list order changes)
    int  overlayScale = 100;  // 50..200 % UI scale for all layouts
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
