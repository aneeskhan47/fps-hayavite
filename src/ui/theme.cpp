#include "ui/theme.h"

#include "config/config.h"
#include "locale/locale.h"

#include <cstdio>
#include <cstring>

// Overlay text color with configurable text opacity.
ImVec4 OvCol(float r, float g, float b, float a)
{
    const float ta = (g_Config.textOpacity / 100.f) * a;
    return ImVec4(r, g, b, ta);
}

ImVec4 OvColV(const ImVec4& c)
{
    return OvCol(c.x, c.y, c.z, c.w);
}

float OverlayBgAlpha(bool ctrlHeld)
{
    if (g_Config.transparentBackground)
        return ctrlHeld ? 0.35f : 0.f;
    const float a = g_Config.opacity / 100.f;
    return ctrlHeld ? (a < 0.55f ? 0.55f : a) : a;
}

bool g_fontsNeedReload = false;

void LoadAppFonts()
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    ImFontGlyphRangesBuilder glyphBuilder;
    glyphBuilder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    glyphBuilder.AddChar((ImWchar)0x2122);
    glyphBuilder.AddChar((ImWchar)0x00A9);
    glyphBuilder.AddChar((ImWchar)0x00AE);
    // Latin Extended-A (Polish, Turkish, French œ, etc.) — small, always include.
    {
        static const ImWchar kLatinExtA[] = { 0x0100, 0x017F, 0 };
        glyphBuilder.AddRanges(kLatinExtA);
    }
    const bool wantCjkZh = (_strnicmp(g_Config.language, "zh", 2) == 0);
    const bool wantCjkJa = (_strnicmp(g_Config.language, "ja", 2) == 0);
    const bool wantCjkKo = (_strnicmp(g_Config.language, "ko", 2) == 0);
    const bool wantCyrillic =
        (_strnicmp(g_Config.language, "ru", 2) == 0) ||
        (_strnicmp(g_Config.language, "uk", 2) == 0) ||
        (_strnicmp(g_Config.language, "bg", 2) == 0);
    const bool wantRtlScript =
        (_strnicmp(g_Config.language, "ar", 2) == 0) ||
        (_strnicmp(g_Config.language, "fa", 2) == 0) ||
        (_strnicmp(g_Config.language, "ur", 2) == 0) ||
        (_strnicmp(g_Config.language, "he", 2) == 0) ||
        (_strnicmp(g_Config.language, "iw", 2) == 0); // old Hebrew code
    if (wantCjkZh)
        glyphBuilder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    if (wantCjkJa)
        glyphBuilder.AddRanges(io.Fonts->GetGlyphRangesJapanese());
    if (wantCjkKo)
        glyphBuilder.AddRanges(io.Fonts->GetGlyphRangesKorean());
    if (wantCyrillic)
        glyphBuilder.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    if (wantRtlScript) {
        // Arabic / Farsi / Urdu + presentation forms; Hebrew block for he.
        static const ImWchar kRtlRanges[] = {
            0x0590, 0x05FF, // Hebrew
            0x0600, 0x06FF, // Arabic
            0x0750, 0x077F, // Arabic Supplement
            0x08A0, 0x08FF, // Arabic Extended-A
            0xFB1D, 0xFB4F, // Hebrew presentation forms
            0xFB50, 0xFDFF, // Arabic Presentation Forms-A
            0xFE70, 0xFEFF, // Arabic Presentation Forms-B
            0
        };
        glyphBuilder.AddRanges(kRtlRanges);
    }

    static ImVector<ImWchar> s_imguiGlyphRanges;
    s_imguiGlyphRanges.clear();
    glyphBuilder.BuildRanges(&s_imguiGlyphRanges);

    ImFont* font = nullptr;
    if (wantCjkZh) {
        font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\msyh.ttc", 17.0f, nullptr,
                                           s_imguiGlyphRanges.Data);
        if (!font)
            font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\msyh.ttf", 17.0f, nullptr,
                                               s_imguiGlyphRanges.Data);
        if (!font)
            font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\simhei.ttf", 17.0f, nullptr,
                                               s_imguiGlyphRanges.Data);
    } else if (wantCjkJa) {
        font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\msgothic.ttc", 17.0f, nullptr,
                                           s_imguiGlyphRanges.Data);
        if (!font)
            font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\YuGothM.ttc", 17.0f, nullptr,
                                               s_imguiGlyphRanges.Data);
        if (!font)
            font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\meiryo.ttc", 17.0f, nullptr,
                                               s_imguiGlyphRanges.Data);
    } else if (wantCjkKo) {
        font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\malgun.ttf", 17.0f, nullptr,
                                           s_imguiGlyphRanges.Data);
    }
    // Segoe UI covers Latin + Arabic/Hebrew; prefer it for RTL scripts and as default/fallback.
    if (!font)
        font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f, nullptr,
                                            s_imguiGlyphRanges.Data);
    if (!font && wantRtlScript) {
        font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\arial.ttf", 17.0f, nullptr,
                                            s_imguiGlyphRanges.Data);
        if (!font)
            font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\tahoma.ttf", 17.0f, nullptr,
                                               s_imguiGlyphRanges.Data);
    }
    if (!font) {
        ImFontConfig fc;
        fc.SizePixels = 16;
        io.Fonts->AddFontDefault(&fc);
    }
}

void ApplyLanguage(const char* lang)
{
    if (!lang || !lang[0]) lang = "en-US";
    snprintf(g_Config.language, sizeof(g_Config.language), "%s", lang);
    locale::Load(g_Config.language);
    locale::ApplyImGuiRtlFlags();
    g_fontsNeedReload = true;
}

// ═══════════════════════════════════════════════════════════════════════════
// ImGui style
// ═══════════════════════════════════════════════════════════════════════════
void ApplyStyle()
{
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 10; s.FrameRounding = 6; s.GrabRounding = 6;
    s.WindowBorderSize = 1; s.FrameBorderSize = 0;
    s.WindowPadding = ImVec2(14, 10);
    s.FramePadding  = ImVec2(8, 5);
    s.ItemSpacing   = ImVec2(10, 8);

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.08f,0.08f,0.10f,1);
    c[ImGuiCol_Border]           = ImVec4(0.25f,0.27f,0.32f,0.6f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.14f,0.14f,0.17f,1);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.20f,0.20f,0.24f,1);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.26f,0.26f,0.30f,1);
    c[ImGuiCol_CheckMark]        = ImVec4(0.30f,0.75f,1.00f,1);
    c[ImGuiCol_SliderGrab]       = ImVec4(0.30f,0.75f,1.00f,1);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.45f,0.85f,1.00f,1);
    c[ImGuiCol_Button]           = ImVec4(0.16f,0.16f,0.20f,1);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.22f,0.22f,0.28f,1);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.28f,0.28f,0.34f,1);
    c[ImGuiCol_Separator]        = ImVec4(0.22f,0.24f,0.28f,1);
}

ImVec4 ColorByLoad(float v, float warn, float crit)
{
    if (v > crit) return ImVec4(1,.3f,.3f,1);
    if (v > warn) return ImVec4(1,.85f,.15f,1);
    return ImVec4(.70f,.70f,.75f,1);
}
