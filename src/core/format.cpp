#include "core/format.h"

#include <cstdio>

void FormatClockTime(int hour, int minute, int second, bool twelveHour, bool showSeconds,
                     const char* am, const char* pm, char* out, size_t outLen)
{
    if (!out || outLen == 0) return;
    out[0] = '\0';

    if (twelveHour) {
        int h = hour % 12;
        if (h == 0) h = 12;
        const char* ampm = (hour < 12) ? am : pm;
        if (showSeconds)
            snprintf(out, outLen, "%d:%02d:%02d %s", h, minute, second, ampm);
        else
            snprintf(out, outLen, "%d:%02d %s", h, minute, ampm);
    } else {
        if (showSeconds)
            snprintf(out, outLen, "%02d:%02d:%02d", hour, minute, second);
        else
            snprintf(out, outLen, "%02d:%02d", hour, minute);
    }
}

Level LevelAbove(float value, float warn, float critical)
{
    if (value > critical) return LEVEL_CRITICAL;
    if (value > warn) return LEVEL_WARN;
    return LEVEL_NORMAL;
}

Level LevelBelow(float value, float good, float warn)
{
    if (value >= good) return LEVEL_NORMAL;
    if (value >= warn) return LEVEL_WARN;
    return LEVEL_CRITICAL;
}

bool ParseHexColor(const char* s, uint32_t* rgb)
{
    if (!s || !rgb) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '#') s++;
    uint32_t v = 0;
    for (int i = 0; i < 6; i++) {
        const char c = s[i];
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        v = (v << 4) | (uint32_t)d;
    }
    const char end = s[6];
    if (end != '\0' && end != ' ' && end != '\t' && end != '\r' && end != '\n') return false;
    *rgb = v;
    return true;
}

void FormatHexColor(uint32_t rgb, char* out, size_t outLen)
{
    if (!out || outLen == 0) return;
    snprintf(out, outLen, "#%06X", (unsigned)(rgb & 0xFFFFFFu));
}
