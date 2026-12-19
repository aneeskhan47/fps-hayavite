// ImGui style, fonts (per language) and overlay colours.
#pragma once

#include "imgui.h"

extern bool g_fontsNeedReload;  // set by ApplyLanguage; the main loop rebuilds the font atlas

void ApplyStyle();
void LoadAppFonts();
void ApplyLanguage(const char* lang);

// Overlay text colour with the configured text opacity applied.
ImVec4 OvCol(float r, float g, float b, float a = 1.f);
ImVec4 OvColV(const ImVec4& c);
float  OverlayBgAlpha(bool ctrlHeld);
// Grey / yellow / red by load percentage.
ImVec4 ColorByLoad(float v, float warn = 70, float crit = 90);
