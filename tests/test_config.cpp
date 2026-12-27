#include "test_framework.h"

#include "config/config.h"

#include <cstdio>
#include <string>

// Each test gets a fresh, empty config directory under %TEMP%.
struct TempConfigDir {
    std::string dir;
    TempConfigDir()
    {
        char tmp[MAX_PATH];
        GetTempPathA(MAX_PATH, tmp);
        char name[MAX_PATH];
        snprintf(name, sizeof(name), "%sfpsoverlay_tests_%lu\\", tmp, GetCurrentProcessId());
        dir = name;
        CreateDirectoryA(dir.c_str(), nullptr);
        Clean();
        SetConfigDirectory(dir.c_str());
    }
    ~TempConfigDir()
    {
        Clean();
        RemoveDirectoryA(dir.c_str());
    }
    void Clean()
    {
        DeleteFileA((dir + "config.ini").c_str());
        DeleteFileA((dir + "fpsoverlay-pawnio-reboot.state").c_str());
    }
    void Set(const char* section, const char* key, const char* value)
    {
        WritePrivateProfileStringA(section, key, value, (dir + "config.ini").c_str());
    }
};

TEST_CASE(Config_ReadingIntervalsAreClamped)
{
    TempConfigDir tmp;
    OverlayConfig c;
    CHECK_EQ(c.statsIntervalSec, 1);
    tmp.Set("Display", "statsIntervalSec", "0");  // would poll without pause
    LoadConfig(c);
    CHECK_EQ(c.statsIntervalSec, 1);
    tmp.Set("Display", "lhwmIntervalSec", "-3");
    LoadConfig(c);
    CHECK_EQ(c.lhwmIntervalSec, 1);
    tmp.Set("Display", "lhwmIntervalSec", "99");
    tmp.Set("Display", "statsIntervalSec", "500");
    LoadConfig(c);
    CHECK_EQ(c.statsIntervalSec, 10);
    CHECK_EQ(c.lhwmIntervalSec, 10);
}

TEST_CASE(Config_SaveThenLoadRoundTrips)
{
    TempConfigDir tmp;
    OverlayConfig a;
    a.showFPS = false;
    a.showFrameTime = true;
    a.vramDisplay = MEM_SHOW_PERCENT;
    a.ramDisplay = MEM_SHOW_GB;
    a.showBattery = true;
    a.settingsWindowH = 700;
    a.showLows = true;
    a.showFrameGraph = true;
    a.lowsWindowSec = 60;
    a.statsIntervalSec = 5;
    a.lhwmIntervalSec = 7;
    a.resetStatsKey = VK_F9;
    a.settingsKey = VK_F8;
    a.showCpuPower = true;
    a.showTime = true;
    a.timeFormat = TIME_FORMAT_12H;
    a.timeShowSeconds = false;
    a.layoutStyle = LAYOUT_STEAM;
    a.useFahrenheit = true;
    a.position = POS_BOTTOM_CENTER;
    a.opacity = 40;
    a.textOpacity = 70;
    a.transparentBackground = true;
    a.toggleKey = VK_F10;
    a.exitKey = VK_F12;
    a.customX = 123.5f;
    a.customY = 77.25f;
    a.selectedGpu = 1;
    snprintf(a.selectedGpuName, sizeof(a.selectedGpuName), "%s", "AMD Radeon RX 6600");
    a.overlayScale = 150;
    a.showGpuCoreFreq = true;
    snprintf(a.cpuFreqPath, sizeof(a.cpuFreqPath), "%s", "/amdcpu/0/clock/1");
    snprintf(a.gpuCoreFreqPath, sizeof(a.gpuCoreFreqPath), "%s", "native:gpu-core");
    snprintf(a.language, sizeof(a.language), "%s", "de");
    a.settingsTab = SETTINGS_TAB_ABOUT;
    SaveConfig(a);

    OverlayConfig b;
    LoadConfig(b);
    CHECK_EQ(b.showFPS, false);
    CHECK_EQ(b.showFrameTime, true);
    CHECK_EQ(b.vramDisplay, MEM_SHOW_PERCENT);
    CHECK_EQ(b.ramDisplay, MEM_SHOW_GB);
    CHECK_EQ(b.showBattery, true);
    CHECK_EQ(b.settingsWindowH, 700);
    CHECK_EQ(b.showLows, true);
    CHECK_EQ(b.showFrameGraph, true);
    CHECK_EQ(b.lowsWindowSec, 60);
    CHECK_EQ(b.statsIntervalSec, 5);
    CHECK_EQ(b.lhwmIntervalSec, 7);
    CHECK_EQ(b.resetStatsKey, VK_F9);
    CHECK_EQ(b.settingsKey, VK_F8);
    CHECK_EQ(b.showCpuPower, true);
    CHECK_EQ(b.showTime, true);
    CHECK_EQ(b.timeFormat, TIME_FORMAT_12H);
    CHECK_EQ(b.timeShowSeconds, false);
    CHECK_EQ(b.layoutStyle, LAYOUT_STEAM);
    CHECK_EQ(b.useFahrenheit, true);
    CHECK_EQ(b.position, POS_BOTTOM_CENTER);
    CHECK_EQ(b.opacity, 40);
    CHECK_EQ(b.textOpacity, 70);
    CHECK_EQ(b.transparentBackground, true);
    CHECK_EQ(b.toggleKey, VK_F10);
    CHECK_EQ(b.exitKey, VK_F12);
    CHECK_NEAR(b.customX, 123.5f, 0.01);
    CHECK_NEAR(b.customY, 77.25f, 0.01);
    CHECK_EQ(b.selectedGpu, 1);
    CHECK_STR(b.selectedGpuName, "AMD Radeon RX 6600");
    CHECK_EQ(b.overlayScale, 150);
    CHECK_EQ(b.showGpuCoreFreq, true);
    CHECK_STR(b.cpuFreqPath, "/amdcpu/0/clock/1");
    CHECK_STR(b.gpuCoreFreqPath, "native:gpu-core");
    CHECK_STR(b.language, "de");
    CHECK_EQ(b.settingsTab, (int)SETTINGS_TAB_ABOUT);
}

TEST_CASE(Config_MissingFileKeepsDefaults)
{
    TempConfigDir tmp;
    OverlayConfig c;
    LoadConfig(c);
    const OverlayConfig defaults;
    CHECK_EQ(c.showFPS, defaults.showFPS);
    CHECK_EQ(c.opacity, defaults.opacity);
    CHECK_EQ(c.layoutStyle, defaults.layoutStyle);
    CHECK_EQ(c.toggleKey, defaults.toggleKey);
    CHECK_STR(c.language, defaults.language);
}

TEST_CASE(Config_MigratesV1Keys)
{
    TempConfigDir tmp;
    tmp.Set("Display", "showCPU", "0");      // pre-split CPU usage + temp flag
    tmp.Set("Display", "showGPU", "1");
    tmp.Set("Layout", "horizontal", "1");    // pre-layoutStyle flag
    tmp.Set("Layout", "position", "1");      // legacy corners: 0=TL 1=TR 2=BL 3=BR
    tmp.Set("Layout", "steamBarScale", "150");

    OverlayConfig c;
    LoadConfig(c);
    CHECK_EQ(c.showCpuUsage, false);
    CHECK_EQ(c.showCpuTemp, false);
    CHECK_EQ(c.showGpuUsage, true);
    CHECK_EQ(c.showGpuTemp, true);
    CHECK_EQ(c.layoutStyle, LAYOUT_HORIZONTAL);
    CHECK_EQ(c.position, POS_TOP_RIGHT);
    CHECK_EQ(c.overlayScale, 150);
    CHECK_EQ(ReadIniInt("Layout", "positionVer", 0), 2);   // migration is written back once

    OverlayConfig again;
    LoadConfig(again);
    CHECK_EQ(again.position, POS_TOP_RIGHT);   // not remapped a second time
}

TEST_CASE(Config_ClampsOutOfRangeValues)
{
    TempConfigDir tmp;
    tmp.Set("Layout", "opacity", "150");
    tmp.Set("Layout", "textOpacity", "5");
    tmp.Set("Layout", "overlayScale", "10");
    tmp.Set("Layout", "layoutStyle", "7");
    tmp.Set("Layout", "positionVer", "2");
    tmp.Set("Layout", "position", "9");
    tmp.Set("Display", "timeFormat", "5");
    tmp.Set("App", "settingsTab", "99");
    tmp.Set("App", "language", "");
    tmp.Set("GPU", "selectedGpu", "-3");
    tmp.Set("FPS", "lowsWindowSec", "1000");
    tmp.Set("Display", "ramDisplay", "9");
    tmp.Set("App", "settingsWindowH", "-5");
    tmp.Set("Hotkeys", "resetStatsKey", "999");
    tmp.Set("Hotkeys", "settingsKey", "-7");

    OverlayConfig c;
    LoadConfig(c);
    CHECK_EQ(c.opacity, 100);
    CHECK_EQ(c.textOpacity, 20);
    CHECK_EQ(c.overlayScale, 50);
    CHECK_EQ(c.layoutStyle, LAYOUT_VERTICAL);
    CHECK_EQ(c.position, POS_TOP_LEFT);
    CHECK_EQ(c.timeFormat, TIME_FORMAT_24H);
    CHECK_EQ(c.settingsTab, (int)SETTINGS_TAB_DISPLAY);
    CHECK_STR(c.language, "en-US");
    CHECK_EQ(c.selectedGpu, 0);
    CHECK_EQ(c.lowsWindowSec, 120);
    CHECK_EQ(c.ramDisplay, MEM_SHOW_BOTH);
    CHECK_EQ(c.settingsWindowH, 0);
    CHECK_EQ(c.resetStatsKey, 0);
    CHECK_EQ(c.settingsKey, 0);
}

TEST_CASE(Config_SaveKeepsPawnIORebootFlag)
{
    TempConfigDir tmp;
    tmp.Set("App", "PawnIORequiresReboot", "1");
    tmp.Set("App", "PawnIOInstallUtcHex", "01DA5C2B3F4E5A60");
    SaveConfig(OverlayConfig{});
    CHECK_EQ(ReadIniInt("App", "PawnIORequiresReboot", 0), 1);
    char hex[48] = {};
    ReadIniStr("App", "PawnIOInstallUtcHex", hex, sizeof(hex));
    CHECK_STR(hex, "01DA5C2B3F4E5A60");
}

TEST_CASE(Config_SaveRestoresRebootFlagFromSidecar)
{
    TempConfigDir tmp;
    CHECK(WritePawnIORebootPendingStateFile("0123456789ABCDEF"));
    SaveConfig(OverlayConfig{});   // config.ini did not exist: flag comes from the sidecar
    CHECK_EQ(ReadIniInt("App", "PawnIORequiresReboot", 0), 1);
    char hex[48] = {};
    ReadIniStr("App", "PawnIOInstallUtcHex", hex, sizeof(hex));
    CHECK_STR(hex, "0123456789ABCDEF");
}

TEST_CASE(Config_SidecarStateFileRoundTrip)
{
    TempConfigDir tmp;
    char hex[32] = {};
    CHECK(!ReadPawnIORebootPendingStateFile(hex, sizeof(hex)));
    CHECK(!WritePawnIORebootPendingStateFile("TOO-SHORT"));
    CHECK(WritePawnIORebootPendingStateFile("00FF00FF00FF00FF"));
    CHECK(ReadPawnIORebootPendingStateFile(hex, sizeof(hex)));
    CHECK_STR(hex, "00FF00FF00FF00FF");
    DeletePawnIORebootPendingStateFile();
    CHECK(!ReadPawnIORebootPendingStateFile(hex, sizeof(hex)));
}

TEST_CASE(Config_WelcomeFlag)
{
    TempConfigDir tmp;
    CHECK(!HasWelcomeBeenShown());
    MarkWelcomeShown();
    CHECK(HasWelcomeBeenShown());
}

TEST_CASE(Config_ThemeRoundTrip)
{
    TempConfigDir tmp;
    OverlayConfig a;
    a.overlayFont = 2;
    a.textEffect = TEXT_EFFECT_OUTLINE;
    a.theme.labelCpu = 0x123456;
    a.theme.critical = 0xFF00FF;
    a.theme.fpsGood = 120;
    a.theme.fpsWarn = 90;
    a.theme.gpuTempCritical = 95;
    SaveConfig(a);
    char hex[16] = {};
    ReadIniStr("Colors", "labelCpu", hex, sizeof(hex));
    CHECK_STR(hex, "#123456");

    OverlayConfig b;
    LoadConfig(b);
    CHECK_EQ(b.overlayFont, 2);
    CHECK_EQ(b.textEffect, TEXT_EFFECT_OUTLINE);
    CHECK_EQ(b.theme.labelCpu, (uint32_t)0x123456);
    CHECK_EQ(b.theme.critical, (uint32_t)0xFF00FF);
    CHECK_EQ(b.theme.normal, OverlayTheme{}.normal);
    CHECK_EQ(b.theme.fpsGood, 120);
    CHECK_EQ(b.theme.fpsWarn, 90);
    CHECK_EQ(b.theme.gpuTempCritical, 95);
}

TEST_CASE(Config_ThemeRejectsBadValues)
{
    TempConfigDir tmp;
    tmp.Set("Colors", "good", "not-a-colour");
    tmp.Set("Thresholds", "loadWarn", "95");       // above loadCritical (90)
    tmp.Set("Thresholds", "cpuTempCritical", "500");
    tmp.Set("Font", "overlayFont", "42");
    tmp.Set("Font", "textEffect", "-1");

    OverlayConfig c;
    LoadConfig(c);
    CHECK_EQ(c.theme.good, OverlayTheme{}.good);   // malformed colour keeps the default
    CHECK_EQ(c.theme.loadWarn, 90);                // pulled down to the critical threshold
    CHECK_EQ(c.theme.cpuTempCritical, 120);
    CHECK_EQ(c.overlayFont, OVERLAY_FONT_DEFAULT);
    CHECK_EQ(c.textEffect, TEXT_EFFECT_NONE);
}

TEST_CASE(Config_TrayRoundTrip)
{
    TempConfigDir tmp;
    OverlayConfig fresh;
    LoadConfig(fresh);  // defaults: off, combined, CPU / GPU usage and temperature ticked
    CHECK(!fresh.trayIcons);
    CHECK_EQ(fresh.trayMode, TRAY_MODE_COMBINED);
    CHECK(fresh.trayStat[TRAY_CPU_USAGE] && fresh.trayStat[TRAY_CPU_TEMP]);
    CHECK(fresh.trayStat[TRAY_GPU_USAGE] && fresh.trayStat[TRAY_GPU_TEMP]);
    CHECK(!fresh.trayStat[TRAY_FPS]);
    CHECK(!fresh.TrayWants(TRAY_CPU_USAGE));  // ticked but the feature is off

    OverlayConfig a = fresh;
    a.trayIcons = true;
    a.trayMode = TRAY_MODE_SEPARATE;
    a.trayStat[TRAY_CPU_TEMP] = false;
    a.trayStat[TRAY_FPS] = true;
    a.trayPrimary = TRAY_FPS;
    a.trayBackground = false;
    a.trayOnly = true;
    SaveConfig(a);

    OverlayConfig b;
    LoadConfig(b);
    CHECK(b.trayIcons);
    CHECK_EQ(b.trayMode, TRAY_MODE_SEPARATE);
    CHECK(!b.trayStat[TRAY_CPU_TEMP]);
    CHECK(b.trayStat[TRAY_FPS]);
    CHECK_EQ(b.trayPrimary, (int)TRAY_FPS);
    CHECK(!b.trayBackground);
    CHECK(b.trayOnly);
    CHECK(b.TrayWants(TRAY_FPS));
    CHECK(!b.TrayWants(TRAY_CPU_TEMP));
}

TEST_CASE(Config_TrayRejectsBadValues)
{
    TempConfigDir tmp;
    tmp.Set("Tray", "mode", "7");
    tmp.Set("Tray", "primary", "99");
    OverlayConfig c;
    LoadConfig(c);
    CHECK_EQ(c.trayMode, TRAY_MODE_COMBINED);
    CHECK_EQ(c.trayPrimary, (int)TRAY_CPU_USAGE);
}
