#include "test_framework.h"

#include "core/format.h"

TEST_CASE(ToDisplayTemp_ConvertsToFahrenheitOnlyWhenAsked)
{
    CHECK_NEAR(ToDisplayTemp(0.f, true), 32.f, 1e-4);
    CHECK_NEAR(ToDisplayTemp(100.f, true), 212.f, 1e-4);
    CHECK_NEAR(ToDisplayTemp(-40.f, true), -40.f, 1e-4);
    CHECK_NEAR(ToDisplayTemp(37.5f, false), 37.5f, 1e-4);
}

TEST_CASE(TempThresholds_MatchCelsiusThresholdsInFahrenheit)
{
    CHECK_NEAR(GetHighTempThreshold(false), 85.f, 1e-4);
    CHECK_NEAR(GetMedTempThreshold(false), 70.f, 1e-4);
    CHECK_NEAR(GetHighTempThreshold(true), ToDisplayTemp(85.f, true), 1e-4);
    CHECK_NEAR(GetMedTempThreshold(true), ToDisplayTemp(70.f, true), 1e-4);
}

TEST_CASE(FormatClockTime_24Hour)
{
    char buf[32];
    FormatClockTime(13, 5, 9, false, true, "AM", "PM", buf, sizeof(buf));
    CHECK_STR(buf, "13:05:09");
    FormatClockTime(9, 7, 3, false, true, "AM", "PM", buf, sizeof(buf));
    CHECK_STR(buf, "09:07:03");
    FormatClockTime(0, 0, 0, false, false, "AM", "PM", buf, sizeof(buf));
    CHECK_STR(buf, "00:00");
}

TEST_CASE(FormatClockTime_12HourUsesGivenSuffixes)
{
    char buf[32];
    FormatClockTime(13, 5, 9, true, true, "AM", "PM", buf, sizeof(buf));
    CHECK_STR(buf, "1:05:09 PM");
    FormatClockTime(0, 0, 0, true, false, "AM", "PM", buf, sizeof(buf));
    CHECK_STR(buf, "12:00 AM");   // midnight
    FormatClockTime(12, 30, 0, true, false, "AM", "PM", buf, sizeof(buf));
    CHECK_STR(buf, "12:30 PM");   // noon
    FormatClockTime(11, 59, 59, true, true, "a.m.", "p.m.", buf, sizeof(buf));
    CHECK_STR(buf, "11:59:59 a.m.");
}

TEST_CASE(FormatClockTime_RespectsBufferSize)
{
    char small[6];
    FormatClockTime(13, 5, 9, false, true, "AM", "PM", small, sizeof(small));
    CHECK_STR(small, "13:05");    // truncated, still terminated

    char untouched[4] = { 'x', 'x', 'x', '\0' };
    FormatClockTime(13, 5, 9, false, true, "AM", "PM", untouched, 0);
    CHECK_STR(untouched, "xxx");
}

TEST_CASE(LevelAbove_LoadAndTemperature)
{
    CHECK_EQ(LevelAbove(50.f, 70.f, 90.f), LEVEL_NORMAL);
    CHECK_EQ(LevelAbove(70.f, 70.f, 90.f), LEVEL_NORMAL);     // "above", not "at"
    CHECK_EQ(LevelAbove(70.5f, 70.f, 90.f), LEVEL_WARN);
    CHECK_EQ(LevelAbove(95.f, 70.f, 90.f), LEVEL_CRITICAL);
}

TEST_CASE(LevelBelow_Fps)
{
    CHECK_EQ(LevelBelow(144.f, 60.f, 30.f), LEVEL_NORMAL);
    CHECK_EQ(LevelBelow(60.f, 60.f, 30.f), LEVEL_NORMAL);
    CHECK_EQ(LevelBelow(45.f, 60.f, 30.f), LEVEL_WARN);
    CHECK_EQ(LevelBelow(29.9f, 60.f, 30.f), LEVEL_CRITICAL);
}

TEST_CASE(HexColor_ParseAndFormat)
{
    uint32_t rgb = 0;
    CHECK(ParseHexColor("#FF8000", &rgb));
    CHECK_EQ(rgb, (uint32_t)0xFF8000);
    CHECK(ParseHexColor("00ff7f", &rgb));
    CHECK_EQ(rgb, (uint32_t)0x00FF7F);
    CHECK(ParseHexColor("  #123abc ", &rgb));
    CHECK_EQ(rgb, (uint32_t)0x123ABC);

    rgb = 0xABCDEF;
    CHECK(!ParseHexColor("#12345", &rgb));     // too short
    CHECK(!ParseHexColor("#1234567", &rgb));   // too long
    CHECK(!ParseHexColor("#GG0000", &rgb));
    CHECK(!ParseHexColor("", &rgb));
    CHECK(!ParseHexColor(nullptr, &rgb));
    CHECK_EQ(rgb, (uint32_t)0xABCDEF);         // untouched on failure

    char buf[16];
    FormatHexColor(0x0A0B0C, buf, sizeof(buf));
    CHECK_STR(buf, "#0A0B0C");
}
