#include "test_framework.h"

#include "core/tray_format.h"

#include <cstring>

static std::string Icon(int stat, float v)
{
    char buf[16];
    FormatTrayIconText(stat, v, buf, sizeof(buf));
    return buf;
}

static std::string Tip(int stat, float v, bool f = false)
{
    char buf[32];
    FormatTrayTooltipValue(stat, v, f, buf, sizeof(buf));
    return buf;
}

TEST_CASE(TrayIconText_FitsInFourCharacters)
{
    CHECK_STR(Icon(TRAY_CPU_USAGE, 45.4f).c_str(), "45");
    CHECK_STR(Icon(TRAY_CPU_USAGE, 99.6f).c_str(), "100");
    CHECK_STR(Icon(TRAY_GPU_TEMP, 62.f).c_str(), "62");
    CHECK_STR(Icon(TRAY_FPS, 143.7f).c_str(), "144");
    CHECK_STR(Icon(TRAY_CPU_CLOCK, 4620.f).c_str(), "4.6");   // MHz -> GHz
    CHECK_STR(Icon(TRAY_GPU_CLOCK, 2505.f).c_str(), "2.5");
    CHECK_STR(Icon(TRAY_CPU_FAN, 850.f).c_str(), "850");
    CHECK_STR(Icon(TRAY_CPU_FAN, 1260.f).c_str(), "1.3k");
    CHECK_STR(Icon(TRAY_GPU_FAN, 12000.f).c_str(), "12k");
    CHECK_STR(Icon(TRAY_FPS, 25000.f).c_str(), "9999");      // clamped
    for (int s = 0; s < TRAY_STAT_COUNT; s++)
        CHECK(strlen(Icon(s, 9876.f).c_str()) <= 4);
}

TEST_CASE(TrayIconText_Unavailable)
{
    CHECK_STR(Icon(TRAY_GPU_TEMP, -1.f).c_str(), "--");
    CHECK_STR(Icon(-1, 5.f).c_str(), "--");
    CHECK_STR(Icon(TRAY_STAT_COUNT, 5.f).c_str(), "--");
}

TEST_CASE(TrayTooltip_Units)
{
    CHECK_STR(Tip(TRAY_CPU_USAGE, 45.f).c_str(), "45%");
    CHECK_STR(Tip(TRAY_CPU_TEMP, 62.f).c_str(), "62\xC2\xB0" "C");
    CHECK_STR(Tip(TRAY_GPU_TEMP, 144.f, true).c_str(), "144\xC2\xB0" "F");
    CHECK_STR(Tip(TRAY_CPU_CLOCK, 4620.f).c_str(), "4.62 GHz");
    CHECK_STR(Tip(TRAY_GPU_FAN, 1250.f).c_str(), "1250 RPM");
    CHECK_STR(Tip(TRAY_GPU_POWER, 115.4f).c_str(), "115 W");
    CHECK_STR(Tip(TRAY_FPS, 144.f).c_str(), "144 FPS");
    CHECK_STR(Tip(TRAY_BATTERY, 80.f).c_str(), "80%");
    CHECK_STR(Tip(TRAY_RAM, -1.f).c_str(), "N/A");
}

TEST_CASE(TrayStat_NamesAndKeysAreUnique)
{
    for (int a = 0; a < TRAY_STAT_COUNT; a++) {
        CHECK(TrayStatName(a)[0] != '\0');
        CHECK(TrayStatIniKey(a)[0] != '\0');
        CHECK(TrayStatGroup(a)[0] != '\0');
        for (int b = a + 1; b < TRAY_STAT_COUNT; b++)
            CHECK(strcmp(TrayStatIniKey(a), TrayStatIniKey(b)) != 0);
    }
}

TEST_CASE(TrayMemoryGB_Format)
{
    char buf[32];
    FormatTrayMemoryGB(1.04f, 8.f, buf, sizeof(buf));
    CHECK_STR(buf, "1.0 / 8 GB");            // whole total: no ".0"
    FormatTrayMemoryGB(7.32f, 15.93f, buf, sizeof(buf));
    CHECK_STR(buf, "7.3 / 15.9 GB");
    FormatTrayMemoryGB(12.f, 31.98f, buf, sizeof(buf));
    CHECK_STR(buf, "12.0 / 32 GB");
    FormatTrayMemoryGB(1.f, 0.f, buf, sizeof(buf));
    CHECK_STR(buf, "");                      // unknown total
    FormatTrayMemoryGB(-1.f, 8.f, buf, sizeof(buf));
    CHECK_STR(buf, "");
}
