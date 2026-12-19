// Unit conversion and text formatting shared by the overlay layouts.
#pragma once

#include <cstddef>

// Helper to convert Celsius to Fahrenheit
inline float ToDisplayTemp(float celsius, bool useFahrenheit) {
    return useFahrenheit ? (celsius * 9.0f / 5.0f + 32.0f) : celsius;
}

// Temperature thresholds (in Celsius) - adjust for F display comparison
inline float GetHighTempThreshold(bool useFahrenheit) { return useFahrenheit ? 185.0f : 85.0f; }
inline float GetMedTempThreshold(bool useFahrenheit) { return useFahrenheit ? 158.0f : 70.0f; }

// Clock text for the overlay: "13:05:09" / "13:05" (24 h) or "1:05:09 PM" / "1:05 PM" (12 h).
// am / pm are the (translated) suffixes.
void FormatClockTime(int hour, int minute, int second, bool twelveHour, bool showSeconds,
                     const char* am, const char* pm, char* out, size_t outLen);
