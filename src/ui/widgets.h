// Shared ImGui widgets: RTL-aware checkboxes / radios / titles, tooltips, clock sparklines,
// settings header link buttons and the hotkey binding row.
#pragma once

#include "imgui.h"

extern int g_listeningFor;  // hotkey being rebound: 0=none, 1=toggle, 2=exit, 3=reset FPS stats, 4=settings

void InitHeaderIconTextures();
void ReleaseHeaderIconTextures();

void DrawMiniSpark(const char* id, const float* hist, int n, float mhz, ImVec2 sz);
void InlineFreqSparkMHz(const char* plotId, const float* hist, int n, float mhz,
                        ImVec2 plotInnerPx, float gapAfterPlot, const ImVec4& txtCol);

void TooltipWrapped(const char* text);
void TooltipWrappedFmt(const char* fmt, ...);
void RtlSectionTitle(const char* text);
void RtlMutedText(const char* text);
bool RtlRadioButton(const char* label, int* v, int v_button);
bool RtlCheckbox(const char* label, bool* v);
bool RtlCheckboxHint(const char* label, bool* v, const char* hint, const ImVec4& hintCol);

float CalcHeaderLinkButtonsWidth();
float CalcHeaderLinkButtonsHeight();
void  DrawHeaderExternalLinkButtonsAt(float x, float y);
void  DrawDeveloperAttributionLine();
void  RtlLabeledValue(const char* labelKey, const char* valueUtf8);
void  DrawHotkeyRow(const char* labelKey, int listenSlot, int& keyVk, bool clearable = false);
