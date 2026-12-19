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
