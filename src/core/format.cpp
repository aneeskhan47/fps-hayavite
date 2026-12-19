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
