#ifndef NOMINMAX
#define NOMINMAX  // std::max / std::clamp, not the windows.h macros
#endif
#include "app/tray_stats.h"

#include "app/app.h"
#include "app/update_checker.h"
#include "app/window.h"
#include "config/config.h"
#include "core/format.h"
#include "core/tray_format.h"
#include "locale/locale.h"
#include "stats/live_stats.h"
#include "stats/sensors.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr UINT kAppIconId   = 1;    // the app's own tray icon (window.cpp)
constexpr UINT kStatIconId0 = 100;  // per-stat icons: 100 + TrayStat

struct Shown {
    bool        added = false;  // per-stat icon is in the tray / combined icon is applied
    std::string text;           // number drawn last time
    COLORREF    color = 0;
    bool        background = false;
    int         size = 0;
    std::wstring tip;
};

Shown s_stat[TRAY_STAT_COUNT];
Shown s_combined;
bool  s_ownAppIcon = false;
ULONGLONG s_lastRefresh = 0;
std::vector<HICON> s_icons(TRAY_STAT_COUNT + 1, nullptr);  // index TRAY_STAT_COUNT = combined

// ── Values ────────────────────────────────────────────────────────────────────

float StatValue(int s)
{
    switch (s) {
    case TRAY_FPS:       return g_fpsCaptureRunning && g_frameStats.samples > 0 ? g_frameStats.fps : -1.f;
    case TRAY_CPU_USAGE: return g_cpuUsage;
    case TRAY_CPU_TEMP:  return g_cpuTempAvailable && g_cpuTemp > 0.f ? g_cpuTemp : -1.f;
    case TRAY_CPU_POWER: return g_lhwmAvailable && !g_lhwmCpuPowerPath.empty() && g_cpuPower > 0.f ? g_cpuPower : -1.f;
    case TRAY_CPU_CLOCK: return g_cpuClockMHz > 0.f ? g_cpuClockMHz : -1.f;
    case TRAY_CPU_FAN:   return g_lhwmAvailable && !g_lhwmCpuFanPath.empty() ? g_cpuFanRpm : -1.f;
    case TRAY_GPU_USAGE: return GpuStatsAvailable() ? g_gpuUsage : -1.f;
    case TRAY_GPU_TEMP:  return GpuStatsAvailable() && g_gpuTemp > 0.f ? g_gpuTemp : -1.f;
    case TRAY_GPU_POWER: return GpuPowerAvailable() && g_gpuPower > 0.f ? g_gpuPower : -1.f;
    case TRAY_GPU_CLOCK: return GpuClockAvailable() && g_gpuCoreClockMHz > 0.f ? g_gpuCoreClockMHz : -1.f;
    case TRAY_GPU_FAN:   return GpuFanAvailable() ? g_gpuFanRpm : -1.f;
    case TRAY_VRAM:      return g_vramTotal > 0.f ? g_vramUsed / g_vramTotal * 100.f : -1.f;
    case TRAY_RAM:       return g_ramTotal > 0.f ? g_ramUsed / g_ramTotal * 100.f : -1.f;
    case TRAY_BATTERY:   return g_battery.present && g_battery.percent >= 0 ? (float)g_battery.percent : -1.f;
    }
    return -1.f;
}

bool IsTempStat(int s) { return s == TRAY_CPU_TEMP || s == TRAY_GPU_TEMP; }

// Value as shown (temperatures in the chosen unit).
float DisplayValue(int s)
{
    const float v = StatValue(s);
    return v >= 0.f && IsTempStat(s) ? ToDisplayTemp(v, g_Config.useFahrenheit) : v;
}

COLORREF ToColorRef(uint32_t rgb) { return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF); }

// Number colour: the theme's warning / critical colours, white otherwise (more legible on the
// taskbar than the overlay's grey). FPS uses the theme's good colour like the overlay.
COLORREF StatColor(int s)
{
    const OverlayTheme& t = g_Config.theme;
    const float v = StatValue(s);
    if (v < 0.f) return RGB(150, 150, 160);
    Level lv = LEVEL_NORMAL;
    switch (s) {
    case TRAY_FPS: {
        const Level f = LevelBelow(v, (float)t.fpsGood, (float)t.fpsWarn);
        return ToColorRef(f == LEVEL_NORMAL ? t.good : f == LEVEL_WARN ? t.warn : t.critical);
    }
    case TRAY_CPU_USAGE: case TRAY_GPU_USAGE: case TRAY_VRAM: case TRAY_RAM:
        lv = LevelAbove(v, (float)t.loadWarn, (float)t.loadCritical); break;
    case TRAY_CPU_TEMP: lv = LevelAbove(v, (float)t.cpuTempWarn, (float)t.cpuTempCritical); break;
    case TRAY_GPU_TEMP: lv = LevelAbove(v, (float)t.gpuTempWarn, (float)t.gpuTempCritical); break;
    case TRAY_BATTERY:
        if (g_battery.charging) return ToColorRef(t.good);
        lv = v <= 15.f ? LEVEL_CRITICAL : v <= 30.f ? LEVEL_WARN : LEVEL_NORMAL; break;
    default: break;
    }
    if (lv == LEVEL_CRITICAL) return ToColorRef(t.critical);
    if (lv == LEVEL_WARN)     return ToColorRef(t.warn);
    return RGB(255, 255, 255);
}

// ── Icon drawing ──────────────────────────────────────────────────────────────

// Small-icon size at the real system DPI (the process itself is DPI-unaware, so ask from a
// DPI-aware thread context): 16 px at 100 %, 20 at 125 %, 24 at 150 %, 32 at 200 %.
int TrayIconSize()
{
    DPI_AWARENESS_CONTEXT prev = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const UINT dpi = GetDpiForSystem();
    if (prev) SetThreadDpiAwarenessContext(prev);
    const int size = MulDiv(16, (int)(dpi ? dpi : 96), 96);
    return std::clamp(size, 16, 64);
}

HFONT CreateIconFont(int height)
{
    // Condensed so 3-4 characters fit; Segoe UI if Bahnschrift is missing (pre-1709 Windows).
    HFONT f = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Bahnschrift SemiBold Condensed");
    return f ? f : CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                               CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

// Coverage (0..1) of a rounded square of side n with corner radius r at pixel (x, y), 4x4 samples.
float RoundedCoverage(int x, int y, int n, float r)
{
    int inside = 0;
    for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
            const float px = x + (sx + 0.5f) / 4.f, py = y + (sy + 0.5f) / 4.f;
            const float cx = std::clamp(px, r, n - r), cy = std::clamp(py, r, n - r);
            const float dx = px - cx, dy = py - cy;
            if (dx * dx + dy * dy <= r * r) inside++;
        }
    return inside / 16.f;
}

// A number icon: `text` centred, as large as fits, in `color`. With `background` a dark rounded
// square sits behind it; without, a dark halo keeps it readable on light taskbars.
HICON RenderNumberIcon(const char* text, COLORREF color, bool background, int n)
{
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    void* maskBits = nullptr;
    HBITMAP maskDib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &maskBits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!maskDib || !maskBits) { DeleteDC(dc); return nullptr; }
    HGDIOBJ oldBmp = SelectObject(dc, maskDib);

    // 1. White text on black: the red channel becomes the text coverage.
    const std::wstring w = locale::ToWide(text);
    const int len = (int)w.size();
    const int pad = background ? std::max(1, n / 16) : 0;
    HFONT font = nullptr;
    SIZE ext = {};
    TEXTMETRICW tm = {};
    for (int h = n + n / 8; h >= n / 3; h--) {  // largest font whose digits fit
        if (font) DeleteObject(font);
        font = CreateIconFont(h);
        SelectObject(dc, font);
        GetTextExtentPoint32W(dc, w.c_str(), len, &ext);
        GetTextMetricsW(dc, &tm);
        const int digitH = tm.tmAscent - tm.tmInternalLeading;
        if (ext.cx <= n - 2 * pad && digitH <= n - 2 * pad - (background ? n / 8 : 0)) break;
    }
    std::fill((uint32_t*)maskBits, (uint32_t*)maskBits + n * n, 0u);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    const int digitH = tm.tmAscent - tm.tmInternalLeading;
    const int x = (n - ext.cx) / 2;
    const int y = (n - digitH) / 2 - tm.tmInternalLeading;  // centre the digits, not the text cell
    TextOutW(dc, x, y, w.c_str(), len);
    GdiFlush();

    // 2. Compose the final straight-alpha pixels.
    std::vector<float> cov(n * n);
    const uint32_t* m = (const uint32_t*)maskBits;
    for (int i = 0; i < n * n; i++) cov[i] = ((m[i] >> 16) & 0xFF) / 255.f;

    void* colorBits = nullptr;
    HBITMAP colorDib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &colorBits, nullptr, 0);
    uint32_t* out = (uint32_t*)colorBits;
    const float tr = GetRValue(color), tg = GetGValue(color), tb = GetBValue(color);
    const float radius = n / 5.f;
    for (int py = 0; py < n; py++) {
        for (int px = 0; px < n; px++) {
            const float c = cov[py * n + px];
            // under-layer: rounded dark square, or a 1 px dark halo around the glyphs
            float ua = 0.f;
            const float ur = 18.f, ug = 18.f, ub = 22.f;
            if (background) {
                ua = RoundedCoverage(px, py, n, radius) * 0.92f;
            } else {
                float halo = 0.f;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        const int qx = px + dx, qy = py + dy;
                        if (qx >= 0 && qy >= 0 && qx < n && qy < n) halo = std::max(halo, cov[qy * n + qx]);
                    }
                ua = halo * 0.85f;
            }
            // text over the under-layer ("over" operator, straight alpha)
            const float a = c + ua * (1.f - c);
            float r = 0, g = 0, b = 0;
            if (a > 0.f) {
                r = (tr * c + ur * ua * (1.f - c)) / a;
                g = (tg * c + ug * ua * (1.f - c)) / a;
                b = (tb * c + ub * ua * (1.f - c)) / a;
            }
            out[py * n + px] = ((uint32_t)(a * 255.f + 0.5f) << 24) | ((uint32_t)(r + 0.5f) << 16) |
                               ((uint32_t)(g + 0.5f) << 8) | (uint32_t)(b + 0.5f);
        }
    }

    SelectObject(dc, oldBmp);
    DeleteObject(font);
    DeleteObject(maskDib);
    DeleteDC(dc);

    std::vector<BYTE> andBits(((n + 15) / 16) * 2 * n, 0);  // all zero: alpha decides
    HBITMAP andMask = CreateBitmap(n, n, 1, 1, andBits.data());
    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmMask = andMask;
    ii.hbmColor = colorDib;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(andMask);
    DeleteObject(colorDib);
    return icon;
}

// ── Tray entries ──────────────────────────────────────────────────────────────

NOTIFYICONDATAW MakeNid(UINT id)
{
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = id;
    nid.uCallbackMessage = WM_TRAYICON;  // same right-click menu as the app icon
    return nid;
}

void CopyTip(NOTIFYICONDATAW& nid, const std::wstring& tip)
{
    const size_t cap = sizeof(nid.szTip) / sizeof(nid.szTip[0]) - 1;
    std::wstring t = tip.size() > cap ? tip.substr(0, cap - 1) + L"\u2026" : tip;
    wcsncpy_s(nid.szTip, t.c_str(), _TRUNCATE);
}

std::wstring Utf8(const std::string& s) { return locale::ToWide(s.c_str()); }

// Tooltip value with unit; VRAM / RAM also get the amount: "46%  7.3 / 15.9 GB".
std::string TooltipValue(int s)
{
    char buf[32];
    FormatTrayTooltipValue(s, DisplayValue(s), g_Config.useFahrenheit, buf, sizeof(buf));
    std::string v = buf;
    if (StatValue(s) >= 0.f && (s == TRAY_VRAM || s == TRAY_RAM)) {
        char gb[32];
        if (s == TRAY_VRAM) FormatTrayMemoryGB(g_vramUsed, g_vramTotal, gb, sizeof(gb));
        else                FormatTrayMemoryGB(g_ramUsed, g_ramTotal, gb, sizeof(gb));
        if (gb[0]) { v += "  "; v += gb; }
    }
    return v;
}

// All selected stats, one line per group: "CPU  12%  55°C  65 W", "RAM  46%  7.3 / 15.9 GB".
std::wstring CombinedTooltip()
{
    std::string tip = g_updateAvailable ? locale::TF("FPS Hayavite - Update available! (%s)", g_latestVersion)
                                        : locale::T("FPS Hayavite");
    const char* groups[] = { "FPS", "CPU", "GPU", "VRAM", "RAM", "Battery" };
    for (const char* grp : groups) {
        std::string line;
        for (int s = 0; s < TRAY_STAT_COUNT; s++) {
            if (!g_Config.trayStat[s] || strcmp(TrayStatGroup(s), grp) != 0) continue;
            if (!line.empty()) line += "  ";
            line += TooltipValue(s);
        }
        if (line.empty()) continue;
        tip += "\n";
        tip += locale::T(grp);
        tip += "  ";
        tip += line;
    }
    return Utf8(tip);
}

void ReplaceIcon(int slot, HICON icon)
{
    if (s_icons[slot]) DestroyIcon(s_icons[slot]);
    s_icons[slot] = icon;
}

void RemoveStatIcon(int s)
{
    if (!s_stat[s].added) return;
    NOTIFYICONDATAW nid = MakeNid(kStatIconId0 + s);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    s_stat[s] = Shown{};
    ReplaceIcon(s, nullptr);
}

void RestoreAppIcon()
{
    if (!s_ownAppIcon) return;
    s_ownAppIcon = false;
    s_combined = Shown{};
    UpdateTrayTooltip();    // re-sends the app icon with its logo and normal tooltip
    ReplaceIcon(TRAY_STAT_COUNT, nullptr);
}

// Draws / updates one icon if anything visible changed. `add` = NIM_ADD rather than NIM_MODIFY.
bool ApplyIcon(Shown& st, int slot, UINT id, const std::string& text, COLORREF color, int size,
               const std::wstring& tip, bool add)
{
    const bool redraw = add || text != st.text || color != st.color || size != st.size ||
                        g_Config.trayBackground != st.background;
    if (!redraw && tip == st.tip) return true;

    NOTIFYICONDATAW nid = MakeNid(id);
    nid.uFlags = NIF_MESSAGE | NIF_TIP;
    CopyTip(nid, tip);
    HICON icon = nullptr;
    if (redraw) {
        icon = RenderNumberIcon(text.c_str(), color, g_Config.trayBackground, size);
        if (!icon) return false;
        nid.uFlags |= NIF_ICON;
        nid.hIcon = icon;
    }
    bool ok = Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &nid) != FALSE;
    if (!ok && add) ok = Shell_NotifyIconW(NIM_MODIFY, &nid) != FALSE;  // already there
    if (!ok) {
        if (icon) DestroyIcon(icon);
        return false;
    }
    if (icon) ReplaceIcon(slot, icon);  // the shell copied it; the old one can go now
    st.added = true;
    st.text = text;
    st.color = color;
    st.size = size;
    st.background = g_Config.trayBackground;
    st.tip = tip;
    return true;
}

int CombinedStat()
{
    if (g_Config.trayStat[g_Config.trayPrimary]) return g_Config.trayPrimary;
    for (int s = 0; s < TRAY_STAT_COUNT; s++)
        if (g_Config.trayStat[s]) return s;
    return -1;
}

} // namespace

void UpdateTrayStats()
{
    if (g_Mode != MODE_OVERLAY || !g_hwnd) return;
    const ULONGLONG now = GetTickCount64();
    if (now - s_lastRefresh < 1000) return;
    s_lastRefresh = now;

    const bool on = g_Config.trayIcons;
    const bool separate = on && g_Config.trayMode == TRAY_MODE_SEPARATE;
    const int size = TrayIconSize();

    // Per-stat icons
    for (int s = 0; s < TRAY_STAT_COUNT; s++) {
        if (!separate || !g_Config.trayStat[s]) { RemoveStatIcon(s); continue; }
        char text[16];
        FormatTrayIconText(s, DisplayValue(s), text, sizeof(text));
        const std::string tipUtf8 = std::string(locale::T(TrayStatName(s))) + ": " + TooltipValue(s);
        if (!ApplyIcon(s_stat[s], s, kStatIconId0 + s, text, StatColor(s), size, Utf8(tipUtf8), !s_stat[s].added))
            s_stat[s] = Shown{};  // retry next second (e.g. Explorer not ready)
    }

    // Combined: the app's own icon shows one stat
    const int primary = CombinedStat();
    if (on && !separate && primary >= 0) {
        char text[16];
        FormatTrayIconText(primary, DisplayValue(primary), text, sizeof(text));
        s_ownAppIcon = true;
        ApplyIcon(s_combined, TRAY_STAT_COUNT, kAppIconId, text, StatColor(primary), size, CombinedTooltip(), false);
    } else {
        RestoreAppIcon();
    }
}

void RemoveTrayStats()
{
    for (int s = 0; s < TRAY_STAT_COUNT; s++) RemoveStatIcon(s);
    s_ownAppIcon = false;
    s_combined = Shown{};
    ReplaceIcon(TRAY_STAT_COUNT, nullptr);
    s_lastRefresh = 0;
}

void InvalidateTrayStats(bool reAdd)
{
    for (int s = 0; s < TRAY_STAT_COUNT; s++) {
        if (reAdd) s_stat[s] = Shown{};    // the shell lost them: add again
        else       s_stat[s].text.clear(); // still there: just redraw
    }
    s_combined.text.clear();
    s_combined.tip.clear();
    s_lastRefresh = 0;
}

bool TrayStatsOwnAppIcon() { return s_ownAppIcon; }
