// ImGui style, fonts (per language) and overlay colours.
#pragma once

#include "imgui.h"

#include <cstdint>

extern bool g_fontsNeedReload;  // set by ApplyLanguage; the main loop rebuilds the font atlas

void ApplyStyle();
void LoadAppFonts();
void ApplyLanguage(const char* lang);

// Overlay text colour with the configured text opacity applied.
ImVec4 OvCol(float r, float g, float b, float a = 1.f);
ImVec4 OvColV(const ImVec4& c);
float  OverlayBgAlpha(bool ctrlHeld);
// Theme colour (0xRRGGBB from g_Config.theme) as an opaque ImVec4.
ImVec4 ThemeCol(uint32_t rgb);
// Normal / warning / critical colour of a load percentage (CPU, GPU, RAM, VRAM).
ImVec4 ColorByLoad(float v);
// Same for a temperature in °C, with the CPU or GPU thresholds.
ImVec4 ColorByTemp(float celsius, bool gpu);
// Good / warning / critical colour of an FPS value.
ImVec4 ColorByFps(float fps);

// Font used by the overlay window (nullptr = the UI font). Rebuilt by LoadAppFonts.
extern ImFont* g_overlayFont;
int         OverlayFontCount();
const char* OverlayFontName(int index);   // display name ("Default", "Bahnschrift", ...)

// Shadow / outline under overlay text: call Begin before drawing the overlay contents and End
// after; End duplicates the geometry drawn in between, offset and darkened, underneath it.
void BeginTextEffect();
void EndTextEffect(int effect, float scale);
