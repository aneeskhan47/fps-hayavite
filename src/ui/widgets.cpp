#include "ui/widgets.h"

#include "app/app.h"
#include "app/window.h"
#include "config/config.h"
#include "locale/locale.h"
#include "locale/rtl_shape.h"
#include "ui/theme.h"

#include <windows.h>
#include <shellapi.h>
#include <wincodec.h>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

#include "imgui_internal.h"

#pragma comment(lib, "windowscodecs.lib")

void DrawMiniSpark(const char* id, const float* hist, int n, float mhz, ImVec2 sz)
{
    if (n >= 2) {
        ImGui::PushStyleColor(ImGuiCol_PlotLines, OvColV(ThemeCol(g_Config.theme.graph)));
        ImGui::PlotLines(id, hist, n, 0, nullptr, FLT_MAX, FLT_MAX, sz);
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }
    if (mhz > 0.f)
        ImGui::TextColored(OvCol(.72f, .72f, .76f, 1), "%s", locale::TF("%.0f MHz", mhz));
    else
        ImGui::TextColored(OvCol(.45f, .45f, .50f, 1), "%s", locale::T("--- MHz"));
}

// Inline spark + MHz for horizontal / Steam rows: ImGui SameLine top-aligns widgets, so we
// vertically center the framed PlotLines and the Text block against each other.
void InlineFreqSparkMHz(const char* plotId, const float* hist, int n, float mhz,
                               ImVec2 plotInnerPx, float gapAfterPlot, const ImVec4& txtCol)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.f, 2.f));
    const ImGuiStyle& st = ImGui::GetStyle();
    const float plotFrameH = plotInnerPx.y + st.FramePadding.y * 2.f;
    const float textH = ImGui::GetTextLineHeight();
    const float rowH = plotFrameH > textH ? plotFrameH : textH;
    const float rowTop = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(rowTop + (rowH - plotFrameH) * 0.5f);
    ImGui::PushStyleColor(ImGuiCol_PlotLines, OvColV(ThemeCol(g_Config.theme.graph)));
    ImGui::PlotLines(plotId, hist, n, 0, nullptr, FLT_MAX, FLT_MAX, plotInnerPx);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::SameLine(0, gapAfterPlot);
    ImGui::SetCursorPosY(rowTop + (rowH - textH) * 0.5f);
    ImGui::TextColored(OvColV(txtCol), "%s", locale::TF("%.0f MHz", mhz));
}

static ID3D11ShaderResourceView* g_texGitHub = nullptr;
static ID3D11ShaderResourceView* g_texKofi   = nullptr;

static bool LoadTextureFromMemory(const unsigned char* data, size_t dataSize,
                                  ID3D11ShaderResourceView** outSrv)
{
    if (!data || dataSize == 0 || !g_pd3dDevice || !outSrv) return false;

    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (FAILED(hr)) return false;

    IWICStream* stream = nullptr;
    hr = factory->CreateStream(&stream);
    if (FAILED(hr)) { factory->Release(); return false; }

    hr = stream->InitializeFromMemory(const_cast<BYTE*>(data), (DWORD)dataSize);
    if (FAILED(hr)) { stream->Release(); factory->Release(); return false; }

    IWICBitmapDecoder* decoder = nullptr;
    hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    stream->Release();
    if (FAILED(hr)) { factory->Release(); return false; }

    IWICBitmapFrameDecode* frame = nullptr;
    hr = decoder->GetFrame(0, &frame);
    decoder->Release();
    if (FAILED(hr)) { factory->Release(); return false; }

    IWICFormatConverter* converter = nullptr;
    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr)) { frame->Release(); factory->Release(); return false; }

    hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                               nullptr, 0.f, WICBitmapPaletteTypeCustom);
    frame->Release();
    if (FAILED(hr)) { converter->Release(); factory->Release(); return false; }

    UINT w = 0, h = 0;
    converter->GetSize(&w, &h);
    if (w == 0 || h == 0) {
        converter->Release();
        factory->Release();
        return false;
    }

    std::vector<BYTE> pixels((size_t)w * (size_t)h * 4);
    hr = converter->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data());
    converter->Release();
    factory->Release();
    if (FAILED(hr)) return false;

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA sub = {};
    sub.pSysMem = pixels.data();
    sub.SysMemPitch = w * 4;

    ID3D11Texture2D* tex = nullptr;
    hr = g_pd3dDevice->CreateTexture2D(&desc, &sub, &tex);
    if (FAILED(hr)) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    hr = g_pd3dDevice->CreateShaderResourceView(tex, &srvDesc, outSrv);
    tex->Release();
    return SUCCEEDED(hr);
}

static bool LoadTextureFromResource(int resId, ID3D11ShaderResourceView** outSrv)
{
    if (!g_hInstance || !outSrv) return false;
    HRSRC res = FindResource(g_hInstance, MAKEINTRESOURCE(resId), RT_RCDATA);
    if (!res) return false;
    HGLOBAL mem = LoadResource(g_hInstance, res);
    if (!mem) return false;
    DWORD size = SizeofResource(g_hInstance, res);
    const void* data = LockResource(mem);
    if (!data || size == 0) return false;
    return LoadTextureFromMemory(static_cast<const unsigned char*>(data), size, outSrv);
}

void InitHeaderIconTextures()
{
    if (!g_texGitHub)
        LoadTextureFromResource(IDR_GITHUB_ICON, &g_texGitHub);
    if (!g_texKofi)
        LoadTextureFromResource(IDR_KOFI_ICON, &g_texKofi);
}

void ReleaseHeaderIconTextures()
{
    if (g_texGitHub) { g_texGitHub->Release(); g_texGitHub = nullptr; }
    if (g_texKofi)   { g_texKofi->Release();   g_texKofi   = nullptr; }
}

// ── Hotkey listener state ──
int  g_listeningFor = 0;   // 0=none, 1=toggle, 2=exit, 3=reset FPS stats, 4=settings

// ═══════════════════════════════════════════════════════════════════════════
// Utility: key name from VK code
// ═══════════════════════════════════════════════════════════════════════════
static const char* GetKeyName(int vk)
{
    static char buf[64];
    UINT sc = MapVirtualKey(vk, MAPVK_VK_TO_VSC);
    LONG lp = sc << 16;

    // Extended-key flag for nav keys
    switch (vk) {
        case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
        case VK_PRIOR:  case VK_NEXT:
        case VK_LEFT:   case VK_RIGHT:  case VK_UP:   case VK_DOWN:
        case VK_NUMLOCK: case VK_SNAPSHOT: case VK_CANCEL:
            lp |= (1 << 24);
            break;
    }

    if (GetKeyNameTextA(lp, buf, sizeof(buf)) > 0)
        return buf;
    snprintf(buf, sizeof(buf), "0x%02X", vk);
    return buf;
}

// Word-wrap tooltip text so it fits narrow settings windows
void TooltipWrapped(const char* text)
{
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 260.f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void TooltipWrappedFmt(const char* fmt, ...)
{
    char buf[640];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TooltipWrapped(buf);
}

// ── RTL layout helpers (Dear ImGui has no built-in RTL; mirror manually) ──
static void RtlAlignNext(float itemWidth)
{
    if (!locale::IsRtl()) return;
    const float avail = ImGui::GetContentRegionAvail().x;
    if (avail > itemWidth)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - itemWidth));
}

void RtlSectionTitle(const char* text)
{
    const ImVec4 col(.55f, .70f, .95f, 1.f);
    if (locale::IsRtl())
        RtlAlignNext(ImGui::CalcTextSize(text).x);
    ImGui::TextColored(col, "%s", text);
}

// Muted helper text. Wraps at the pane edge when too long for one line (translations are often
// longer than English, and CJK text has no spaces to break on); RTL lines stay right-aligned.
void RtlMutedText(const char* text)
{
    const ImVec4 col(.45f, .45f, .50f, 1);
    const float avail = ImGui::GetContentRegionAvail().x;
    if (avail <= 1.f || ImGui::CalcTextSize(text).x <= avail) {
        if (locale::IsRtl())
            RtlAlignNext(ImGui::CalcTextSize(text).x);
        ImGui::TextColored(col, "%s", text);
        return;
    }
    if (!locale::IsRtl()) {
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + avail);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        return;
    }
    // RTL: the shaped text is in visual order per line (locale::T reverses each '\n' line), so
    // the visual start of a paragraph is its logical end. Fill each line with words taken from
    // the visual end, and draw it right-aligned.
    const char* s = text;
    const char* end = text + strlen(text);
    const float startX = ImGui::GetCursorPosX();
    while (s <= end) {
        const char* nl = static_cast<const char*>(memchr(s, '\n', (size_t)(end - s)));
        const char* paraEnd = nl ? nl : end;
        for (const char* lineEnd = paraEnd; lineEnd > s;) {
            const char* lineStart = lineEnd;
            while (lineStart > s) {
                const char* word = lineStart - 1;  // the space before the words taken so far
                while (word > s && word[-1] != ' ') word--;
                if (lineStart < lineEnd && ImGui::CalcTextSize(word, lineEnd).x > avail) break;
                lineStart = word;
            }
            const char* from = lineStart;
            while (from < lineEnd && *from == ' ') from++;
            const float w = ImGui::CalcTextSize(from, lineEnd).x;
            ImGui::SetCursorPosX(startX + (avail > w ? avail - w : 0.f));
            ImGui::PushStyleColor(ImGuiCol_Text, col);
            ImGui::TextUnformatted(from, lineEnd);
            ImGui::PopStyleColor();
            lineEnd = lineStart;
            while (lineEnd > s && lineEnd[-1] == ' ') lineEnd--;  // the break's space ends no line
        }
        if (!nl) break;
        s = nl + 1;
    }
}

// ImGui RadioButton always puts the circle on the left; for RTL put label then circle on the right.
// Dear ImGui has no RTL layout — only right-align when starting a new line (not mid-SameLine).
bool RtlRadioButton(const char* label, int* v, int v_button)
{
    if (!locale::IsRtl())
        return ImGui::RadioButton(label, v, v_button);

    ImGui::PushID(label);
    const ImGuiStyle& st = ImGui::GetStyle();
    const float radioSz = ImGui::GetFrameHeight();
    const ImVec2 labelSz = ImGui::CalcTextSize(label, nullptr, true);
    const float total = labelSz.x + st.ItemInnerSpacing.x + radioSz;
    const float lineStartX = ImGui::GetWindowContentRegionMin().x;
    if (ImGui::GetCursorPosX() <= lineStartX + 1.0f)
        RtlAlignNext(total);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(0, st.ItemInnerSpacing.x);
    bool pressed = ImGui::RadioButton("##rb", *v == v_button);
    if (pressed)
        *v = v_button;
    ImGui::PopID();
    return pressed;
}

bool RtlCheckbox(const char* label, bool* v)
{
    if (!locale::IsRtl())
        return ImGui::Checkbox(label, v);

    ImGui::PushID(label);
    ImGui::PushTextWrapPos(-1.0f);
    const ImGuiStyle& st = ImGui::GetStyle();
    const float boxSz = ImGui::GetFrameHeight();
    const ImVec2 labelSz = ImGui::CalcTextSize(label, nullptr, true);
    const float total = labelSz.x + st.ItemInnerSpacing.x + boxSz;
    const float lineStartX = ImGui::GetWindowContentRegionMin().x;
    if (ImGui::GetCursorPosX() <= lineStartX + 1.0f)
        RtlAlignNext(total);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(0, st.ItemInnerSpacing.x);
    bool pressed = ImGui::Checkbox("##cb", v);
    ImGui::PopTextWrapPos();
    ImGui::PopID();
    return pressed;
}

// Pack optional trailing hint with the checkbox so SameLine cannot stretch across the pane.
bool RtlCheckboxHint(const char* label, bool* v, const char* hint, const ImVec4& hintCol)
{
    if (!hint || !hint[0])
        return RtlCheckbox(label, v);

    if (!locale::IsRtl()) {
        const bool pressed = ImGui::Checkbox(label, v);
        ImGui::SameLine();
        ImGui::TextColored(hintCol, "%s", hint);
        return pressed;
    }

    ImGui::PushID(label);
    ImGui::PushTextWrapPos(-1.0f);
    const ImGuiStyle& st = ImGui::GetStyle();
    const float boxSz = ImGui::GetFrameHeight();
    const float labelW = ImGui::CalcTextSize(label, nullptr, true).x;
    const float hintW = ImGui::CalcTextSize(hint).x;
    const float gap = st.ItemSpacing.x;
    // RTL reading (right→left): checkbox → white label → status ("after" the label).
    // ImGui draws LTR, so: hint | label | checkbox
    const float total = hintW + gap + labelW + st.ItemInnerSpacing.x + boxSz;
    const float lineStartX = ImGui::GetWindowContentRegionMin().x;
    if (ImGui::GetCursorPosX() <= lineStartX + 1.0f)
        RtlAlignNext(total);

    ImGui::BeginGroup();
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, hintCol);
    ImGui::TextUnformatted(hint);
    ImGui::PopStyleColor();
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted(label);
    ImGui::SameLine(0, st.ItemInnerSpacing.x);
    const bool pressed = ImGui::Checkbox("##cb", v);
    ImGui::EndGroup();
    ImGui::PopTextWrapPos();
    ImGui::PopID();
    return pressed;
}

static constexpr float kHdrBtnIconSz     = 11.f;
static constexpr float kHdrBtnPadX       = 6.f;
static constexpr float kHdrBtnPadY       = 2.f;
static constexpr float kHdrBtnGapIcon    = 4.f;
static constexpr float kHdrBtnStackGap   = 3.f;
static constexpr float kHdrBtnFontScale  = 0.78f;

static float CalcHeaderLinkButtonWidth(const char* label, float iconSz, float padX, float gapAfterIcon)
{
    ImGui::SetWindowFontScale(kHdrBtnFontScale);
    const float w = padX * 2.f + iconSz + gapAfterIcon + ImGui::CalcTextSize(label).x;
    ImGui::SetWindowFontScale(1.0f);
    return w;
}

static float CalcHeaderLinkButtonHeight(float iconSz)
{
    ImGui::SetWindowFontScale(kHdrBtnFontScale);
    const float textH = ImGui::CalcTextSize("Buy me a coffee").y;
    ImGui::SetWindowFontScale(1.0f);
    return (iconSz > textH ? iconSz : textH) + kHdrBtnPadY * 2.f;
}

static bool DrawHeaderLinkButton(const char* id, ImTextureID iconTex, float iconSz,
                                 const char* label, const char* url, float forcedW = 0.f)
{
    const float padX = kHdrBtnPadX;
    const float padY = kHdrBtnPadY;
    const float gapAfterIcon = kHdrBtnGapIcon;
    const bool rtl = locale::IsRtl();

    ImGui::SetWindowFontScale(kHdrBtnFontScale);
    const ImVec2 textSz = ImGui::CalcTextSize(label);
    ImGui::SetWindowFontScale(1.0f);

    const float btnW = forcedW > 0.f
        ? forcedW
        : (padX * 2.f + iconSz + gapAfterIcon + textSz.x);
    const ImVec2 btnSz(btnW,
                       (iconSz > textSz.y ? iconSz : textSz.y) + padY * 2.f);

    ImGui::PushID(id);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.13f, 0.14f, 0.17f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.17f, 0.18f, 0.22f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.11f, 0.12f, 0.15f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_Border,        ImVec4(0.22f, 0.24f, 0.28f, 0.35f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);

    const bool pressed = ImGui::Button("##btn", btnSz);
    const ImRect bb(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float midY = (bb.Min.y + bb.Max.y) * 0.5f;

    // RTL: text then icon (mirrored chrome). LTR: icon then text.
    float iconX, textX;
    if (rtl) {
        textX = bb.Min.x + padX;
        iconX = bb.Max.x - padX - iconSz;
    } else {
        iconX = bb.Min.x + padX;
        textX = bb.Min.x + padX + iconSz + gapAfterIcon;
    }

    if (iconTex) {
        const ImVec2 iconMin(iconX, midY - iconSz * 0.5f);
        const ImVec2 iconMax(iconMin.x + iconSz, midY + iconSz * 0.5f);
        dl->AddImage(iconTex, iconMin, iconMax, ImVec2(0, 0), ImVec2(1, 1),
                     IM_COL32(170, 175, 185, 255));
    }

    ImFont* font = ImGui::GetFont();
    const float scaledSize = ImGui::GetFontSize() * kHdrBtnFontScale;
    dl->AddText(font, scaledSize,
                ImVec2(textX, midY - textSz.y * 0.5f),
                IM_COL32(165, 170, 180, 255), label);

    if (pressed)
        ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(4);
    ImGui::PopID();
    return pressed;
}

float CalcHeaderLinkButtonsWidth()
{
    const float githubW = CalcHeaderLinkButtonWidth(locale::T("View on GitHub"), kHdrBtnIconSz, kHdrBtnPadX, kHdrBtnGapIcon);
    const float kofiW   = CalcHeaderLinkButtonWidth(locale::T("Buy me a coffee"), kHdrBtnIconSz, kHdrBtnPadX, kHdrBtnGapIcon);
    return githubW > kofiW ? githubW : kofiW;
}

float CalcHeaderLinkButtonsHeight()
{
    return CalcHeaderLinkButtonHeight(kHdrBtnIconSz) * 2.f + kHdrBtnStackGap;
}

void DrawHeaderExternalLinkButtonsAt(float x, float y)
{
    const float btnW = CalcHeaderLinkButtonsWidth();
    const float btnH = CalcHeaderLinkButtonHeight(kHdrBtnIconSz);

    ImGui::SetCursorPos(ImVec2(x, y));
    DrawHeaderLinkButton("github", (ImTextureID)g_texGitHub, kHdrBtnIconSz,
                         locale::T("View on GitHub"), "https://github.com/aneeskhan47/fps-overlay", btnW);
    ImGui::SetCursorPos(ImVec2(x, y + btnH + kHdrBtnStackGap));
    DrawHeaderLinkButton("kofi", (ImTextureID)g_texKofi, kHdrBtnIconSz,
                         locale::T("Buy me a coffee"), "https://ko-fi.com/aneeskhan47", btnW);
}

void DrawDeveloperAttributionLine()
{
    if (locale::IsRtl()) {
        // Build exact visual LTR order: «و المساهمون aneeskhan47 طوّره»
        // Shape each RTL phrase alone, then join — never reshape the mixed string.
        static char line[384];
        const std::string left = locale::ShapeRtlForImGui(locale::TRaw("& contributors"));
        const std::string right = locale::ShapeRtlForImGui(locale::TRaw("Developed by"));
        snprintf(line, sizeof(line), "%s aneeskhan47 %s", left.c_str(), right.c_str());
        ImGui::PushTextWrapPos(-1.0f);
        RtlAlignNext(ImGui::CalcTextSize(line).x);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.55f, .75f, 1.f, 1.f));
        ImGui::TextUnformatted(line);
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                ShellExecuteA(nullptr, "open",
                    "https://github.com/aneeskhan47/fps-overlay/graphs/contributors?all=1",
                    nullptr, nullptr, SW_SHOWNORMAL);
        }
        return;
    }

    const char* developed = locale::T("Developed by aneeskhan47 & ");
    const char* contrib = locale::T("contributors");
    ImGui::TextColored(ImVec4(.45f,.45f,.5f,1), "%s", developed);
    ImGui::SameLine(0, 0);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.55f,.75f,1.f,1));
    ImGui::TextUnformatted(contrib);
    if (ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            ShellExecuteA(nullptr, "open",
                "https://github.com/aneeskhan47/fps-overlay/graphs/contributors?all=1",
                nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::PopStyleColor();
}

void RtlLabeledValue(const char* labelKey, const char* valueUtf8)
{
    const char* label = locale::T(labelKey);
    const char* value = valueUtf8 ? valueUtf8 : "";
    const ImVec4 col(.50f, .50f, .55f, 1.f);
    if (!locale::IsRtl()) {
        ImGui::TextColored(col, "%s%s", label, value);
        return;
    }
    // Tight group on the right — never use wrapping Text() (it splits value/label).
    const float gap = ImGui::CalcTextSize(" ").x;
    const float total = ImGui::CalcTextSize(value).x + gap + ImGui::CalcTextSize(label).x;
    ImGui::PushTextWrapPos(-1.0f);
    RtlAlignNext(total);
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::TextUnformatted(value);
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    ImGui::PopTextWrapPos();
}

void DrawHotkeyRow(const char* labelKey, int listenSlot, int& keyVk, bool clearable)
{
    const char* label = locale::T(labelKey);
    const bool listening = (g_listeningFor == listenSlot);
    const char* listenHint = locale::T("Press any key...  ");
    // Button IDs are made unique by PushID(listenSlot); the ##1 / ##2 suffixes are kept so the
    // existing translations still match.
    const char* changeLbl = (listenSlot == 2) ? locale::T("Change##2") : locale::T("Change##1");
    const char* cancelLbl = (listenSlot == 2) ? locale::T("Cancel##2") : locale::T("Cancel##1");
    const char* clearLbl = locale::T("Clear");
    const char* keyName = listening ? listenHint : (keyVk == 0 ? locale::T("(not set)") : GetKeyName(keyVk));
    const bool showClear = clearable && !listening && keyVk != 0;

    ImGui::PushID(listenSlot);
    if (!locale::IsRtl()) {
        const float labelEnd = ImGui::GetCursorPosX() + ImGui::CalcTextSize(label).x + 10.f;
        ImGui::Text("%s", label);
        ImGui::SameLine(labelEnd > 130.f ? labelEnd : 130.f);  // long translations push the key right
        if (listening) {
            ImGui::TextColored(ImVec4(1, .8f, .2f, 1), "%s", listenHint);
            ImGui::SameLine();
            if (ImGui::SmallButton(cancelLbl)) g_listeningFor = 0;
        } else {
            ImGui::Text("%s", keyName);
            ImGui::SameLine();
            if (ImGui::SmallButton(changeLbl)) g_listeningFor = listenSlot;
            if (showClear) {
                ImGui::SameLine();
                if (ImGui::SmallButton(clearLbl)) keyVk = 0;
            }
        }
        ImGui::PopID();
        return;
    }

    // Pack tightly on the right — no %-12 padding (that created a huge visual gap).
    const char* btnLbl = listening ? cancelLbl : changeLbl;
    const float gap = 8.f;
    const float labelW = ImGui::CalcTextSize(label).x;
    const float keyW = ImGui::CalcTextSize(keyName).x;
    const float btnW = ImGui::CalcTextSize(btnLbl).x + ImGui::GetStyle().FramePadding.x * 2.f;
    const float clearW = showClear ? ImGui::CalcTextSize(clearLbl).x + ImGui::GetStyle().FramePadding.x * 2.f + gap : 0.f;
    RtlAlignNext(clearW + btnW + gap + keyW + gap + labelW);

    ImGui::BeginGroup();
    if (showClear) {
        if (ImGui::SmallButton(clearLbl)) keyVk = 0;
        ImGui::SameLine(0, gap);
    }
    if (listening) {
        if (ImGui::SmallButton(btnLbl)) g_listeningFor = 0;
        ImGui::SameLine(0, gap);
        ImGui::TextColored(ImVec4(1, .8f, .2f, 1), "%s", keyName);
    } else {
        if (ImGui::SmallButton(btnLbl)) g_listeningFor = listenSlot;
        ImGui::SameLine(0, gap);
        ImGui::TextUnformatted(keyName);
    }
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted(label);
    ImGui::EndGroup();
    ImGui::PopID();
}