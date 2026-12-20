#include "ui/theme.h"

#include "config/config.h"
#include "core/format.h"
#include "locale/locale.h"

#include <cstdio>
#include <cstring>
#include <vector>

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
ImFont* g_overlayFont = nullptr;

struct OverlayFontOpt { const char* name; const char* file; };
static const OverlayFontOpt kOverlayFonts[OVERLAY_FONT_COUNT] = {
    { "Default", nullptr },
    { "Segoe UI Semibold", "C:\\Windows\\Fonts\\seguisb.ttf" },
    { "Bahnschrift", "C:\\Windows\\Fonts\\bahnschrift.ttf" },
    { "Consolas", "C:\\Windows\\Fonts\\consola.ttf" },
    { "Arial Bold", "C:\\Windows\\Fonts\\arialbd.ttf" },
    { "Verdana", "C:\\Windows\\Fonts\\verdana.ttf" },
    { "Tahoma", "C:\\Windows\\Fonts\\tahoma.ttf" },
};

int OverlayFontCount() { return OVERLAY_FONT_COUNT; }

const char* OverlayFontName(int index)
{
    return (index >= 0 && index < OVERLAY_FONT_COUNT) ? kOverlayFonts[index].name : "";
}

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

    // The UI font for the language; remember its file so the overlay font can fall back to it.
    const char* uiFontFile = nullptr;
    auto addUi = [&](const char* file) -> ImFont* {
        ImFont* f = io.Fonts->AddFontFromFileTTF(file, 17.0f, nullptr, s_imguiGlyphRanges.Data);
        if (f) uiFontFile = file;
        return f;
    };
    ImFont* font = nullptr;
    if (wantCjkZh) {
        font = addUi("C:\\Windows\\Fonts\\msyh.ttc");
        if (!font) font = addUi("C:\\Windows\\Fonts\\msyh.ttf");
        if (!font) font = addUi("C:\\Windows\\Fonts\\simhei.ttf");
    } else if (wantCjkJa) {
        font = addUi("C:\\Windows\\Fonts\\msgothic.ttc");
        if (!font) font = addUi("C:\\Windows\\Fonts\\YuGothM.ttc");
        if (!font) font = addUi("C:\\Windows\\Fonts\\meiryo.ttc");
    } else if (wantCjkKo) {
        font = addUi("C:\\Windows\\Fonts\\malgun.ttf");
    }
    // Segoe UI covers Latin + Arabic/Hebrew; prefer it for RTL scripts and as default/fallback.
    if (!font)
        font = addUi("C:\\Windows\\Fonts\\segoeui.ttf");
    if (!font && wantRtlScript) {
        font = addUi("C:\\Windows\\Fonts\\arial.ttf");
        if (!font) font = addUi("C:\\Windows\\Fonts\\tahoma.ttf");
    }
    if (!font) {
        ImFontConfig fc;
        fc.SizePixels = 16;
        io.Fonts->AddFontDefault(&fc);
    }

    // Overlay font (Colors page). Glyphs it lacks (CJK, Arabic, Cyrillic in some fonts) come
    // from the UI font merged behind it.
    g_overlayFont = nullptr;
    const int ovIdx = g_Config.overlayFont;
    if (ovIdx > OVERLAY_FONT_DEFAULT && ovIdx < OVERLAY_FONT_COUNT) {
        g_overlayFont = io.Fonts->AddFontFromFileTTF(kOverlayFonts[ovIdx].file, 17.0f, nullptr,
                                                     s_imguiGlyphRanges.Data);
        if (g_overlayFont && uiFontFile) {
            ImFontConfig merge;
            merge.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(uiFontFile, 17.0f, &merge, s_imguiGlyphRanges.Data);
        }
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

ImVec4 ThemeCol(uint32_t rgb)
{
    return ImVec4(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, 1.f);
}

static ImVec4 LevelCol(Level level)
{
    const OverlayTheme& t = g_Config.theme;
    return ThemeCol(level == LEVEL_CRITICAL ? t.critical : level == LEVEL_WARN ? t.warn : t.normal);
}

ImVec4 ColorByLoad(float v)
{
    return LevelCol(LevelAbove(v, (float)g_Config.theme.loadWarn, (float)g_Config.theme.loadCritical));
}

ImVec4 ColorByTemp(float celsius, bool gpu)
{
    const OverlayTheme& t = g_Config.theme;
    return gpu ? LevelCol(LevelAbove(celsius, (float)t.gpuTempWarn, (float)t.gpuTempCritical))
               : LevelCol(LevelAbove(celsius, (float)t.cpuTempWarn, (float)t.cpuTempCritical));
}

ImVec4 ColorByFps(float fps)
{
    const OverlayTheme& t = g_Config.theme;
    const Level level = LevelBelow(fps, (float)t.fpsGood, (float)t.fpsWarn);
    return ThemeCol(level == LEVEL_NORMAL ? t.good : level == LEVEL_WARN ? t.warn : t.critical);
}

// ═══════════════════════════════════════════════════════════════════════════
// Overlay text shadow / outline
// ═══════════════════════════════════════════════════════════════════════════
static int s_fxVtx0 = 0, s_fxIdx0 = 0, s_fxCmd0 = 0;

void BeginTextEffect()
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    s_fxVtx0 = dl->VtxBuffer.Size;
    s_fxIdx0 = dl->IdxBuffer.Size;
    s_fxCmd0 = dl->CmdBuffer.Size;
}

void EndTextEffect(int effect, float scale)
{
    if (effect != TEXT_EFFECT_SHADOW && effect != TEXT_EFFECT_OUTLINE) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Only when everything since Begin went into the same draw command (same texture and clip
    // rect); otherwise reordering indices could draw parts with the wrong state. Skip that frame.
    if (dl->CmdBuffer.Size != s_fxCmd0) return;
    const int vtxN = dl->VtxBuffer.Size - s_fxVtx0;
    const int idxN = dl->IdxBuffer.Size - s_fxIdx0;
    if (vtxN <= 0 || idxN <= 0) return;

    const float d = scale < 1.f ? 1.f : scale;
    const ImVec2 shadowOffs[] = { ImVec2(d, d) };
    const ImVec2 outlineOffs[] = { ImVec2(-d, 0), ImVec2(d, 0), ImVec2(0, -d), ImVec2(0, d) };
    const ImVec2* offs = effect == TEXT_EFFECT_SHADOW ? shadowOffs : outlineOffs;
    const int copies = effect == TEXT_EFFECT_SHADOW ? 1 : 4;
    if (sizeof(ImDrawIdx) == 2 && (size_t)dl->_VtxCurrentIdx + (size_t)vtxN * copies > 0xFFFF) return;

    // Indices drawn since Begin; they become [copy 0]..[copy N-1][original] so the dark copies
    // are drawn first, under the text.
    std::vector<ImDrawIdx> orig(dl->IdxBuffer.Data + s_fxIdx0, dl->IdxBuffer.Data + s_fxIdx0 + idxN);
    dl->PrimReserve(idxN * copies, vtxN * copies);  // may reallocate: take pointers afterwards
    ImDrawVert* src = dl->VtxBuffer.Data + s_fxVtx0;
    ImDrawVert* dst = dl->_VtxWritePtr;
    for (int k = 0; k < copies; k++) {
        for (int i = 0; i < vtxN; i++) {
            ImDrawVert v = src[i];
            v.pos.x += offs[k].x;
            v.pos.y += offs[k].y;
            const unsigned a = (v.col >> IM_COL32_A_SHIFT) & 0xFF;
            v.col = IM_COL32(0, 0, 0, (a * 200) / 255);
            *dst++ = v;
        }
    }
    dl->_VtxWritePtr = dst;
    dl->_VtxCurrentIdx += (unsigned)(vtxN * copies);

    ImDrawIdx* idx = dl->IdxBuffer.Data + s_fxIdx0;
    for (int k = 0; k < copies; k++)
        for (int j = 0; j < idxN; j++)
            *idx++ = (ImDrawIdx)(orig[j] + vtxN * (k + 1));
    for (int j = 0; j < idxN; j++)
        *idx++ = orig[j];
    dl->_IdxWritePtr = idx;
}