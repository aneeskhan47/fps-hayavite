#include "app/window.h"

#include "app/app.h"
#include "app/tray_stats.h"
#include "app/update_checker.h"
#include "config/config.h"
#include "locale/locale.h"
#include "stats/live_stats.h"
#include "ui/widgets.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND, UINT, WPARAM, LPARAM);

ID3D11Device*           g_pd3dDevice        = nullptr;
ID3D11DeviceContext*    g_pd3dDeviceContext  = nullptr;
IDXGISwapChain*         g_pSwapChain        = nullptr;
ID3D11RenderTargetView* g_pRenderTargetView = nullptr;

static NOTIFYICONDATA g_nid = {};

void AppendMenuUtf8(HMENU m, UINT flags, UINT_PTR id, const char* utf8)
{
    const std::wstring w = locale::ToWide(utf8);
    AppendMenuW(m, flags, id, w.c_str());
}

// ═══════════════════════════════════════════════════════════════════════════
// Tray icon
// ═══════════════════════════════════════════════════════════════════════════
void AddTrayIcon()
{
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize           = sizeof(g_nid);
    g_nid.hWnd             = g_hwnd;
    g_nid.uID              = 1;
    g_nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    // Load embedded icon (resource ID 1), fallback to default if not found
    g_nid.hIcon            = LoadIcon(g_hInstance, MAKEINTRESOURCE(1));
    if (!g_nid.hIcon)
        g_nid.hIcon        = LoadIcon(nullptr, IDI_APPLICATION);
    lstrcpy(g_nid.szTip, locale::T("FPS Hayavite"));
    Shell_NotifyIcon(NIM_ADD, &g_nid);
}

void RemoveTrayIcon() { Shell_NotifyIcon(NIM_DELETE, &g_nid); }

void UpdateTrayTooltip()
{
    // The combined stat icon owns the app icon (number + stats tooltip, incl. the update notice).
    if (TrayStatsOwnAppIcon()) { InvalidateTrayStats(false); return; }
    if (g_updateAvailable) {
        snprintf(g_nid.szTip, sizeof(g_nid.szTip), "%s",
                 locale::TF("FPS Hayavite - Update available! (%s)", g_latestVersion));
    } else {
        lstrcpy(g_nid.szTip, locale::T("FPS Hayavite"));
    }
    Shell_NotifyIcon(NIM_MODIFY, &g_nid);
}

// ═══════════════════════════════════════════════════════════════════════════
// DX11
// ═══════════════════════════════════════════════════════════════════════════
bool CreateDeviceD3D(HWND hWnd)
{
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL got;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &sd,
            &g_pSwapChain, &g_pd3dDevice, &got, &g_pd3dDeviceContext)))
        return false;
    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D()
{
    CleanupRenderTarget();
    if (g_pSwapChain)        { g_pSwapChain->Release();        g_pSwapChain        = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice)        { g_pd3dDevice->Release();        g_pd3dDevice        = nullptr; }
}

void CreateRenderTarget()
{
    ID3D11Texture2D* buf = nullptr;
    g_pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buf));
    if (buf) { g_pd3dDevice->CreateRenderTargetView(buf, nullptr, &g_pRenderTargetView); buf->Release(); }
    ForceNextPresent();
}

void CleanupRenderTarget()
{
    // ResizeBuffers fails while the old back buffer is still bound to the context.
    if (g_pd3dDeviceContext) g_pd3dDeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
    if (g_pRenderTargetView) { g_pRenderTargetView->Release(); g_pRenderTargetView = nullptr; }
}

// ═══════════════════════════════════════════════════════════════════════════
// Backend / mode helpers
// ═══════════════════════════════════════════════════════════════════════════
void ShutdownBackends()
{
    // Must release app textures before destroying the D3D device (otherwise SRVs dangle).
    ReleaseHeaderIconTextures();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    CleanupDeviceD3D();
}

void InitBackends()
{
    CreateDeviceD3D(g_hwnd);
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
    InitHeaderIconTextures();
}

// Toggle click-through mode on the overlay window
void SetClickThrough(bool enable)
{
    LONG_PTR style = GetWindowLongPtr(g_hwnd, GWL_EXSTYLE);
    if (enable)
        style |= WS_EX_TRANSPARENT;
    else
        style &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtr(g_hwnd, GWL_EXSTYLE, style);
}

// WS_EX_TOPMOST only orders the overlay above the other topmost windows at the moment it is
// shown. Many borderless games make their own window topmost, and activating a topmost window
// moves it to the top of that band, so a game started before the overlay (or simply switched
// back to) ends up covering it. Re-asserting HWND_TOPMOST puts the overlay back on top.
void BringOverlayToTop()
{
    if (!g_hwnd) return;
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
}

static RECT PrimaryWorkArea()
{
    RECT wa{};
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    return wa;
}

int SettingsWindowMinHeight()
{
    const RECT wa = PrimaryWorkArea();
    const int workH = wa.bottom - wa.top;
    return workH > 0 && workH < kConfigDlgMinOuterH ? workH : kConfigDlgMinOuterH;
}

void GetSettingsWindowRect(int* x, int* y, int* w, int* h)
{
    const RECT wa = PrimaryWorkArea();
    const int workW = wa.right - wa.left;
    const int workH = wa.bottom - wa.top;
    int height = g_Config.settingsWindowH > 0 ? g_Config.settingsWindowH : kConfigDlgDefaultOuterH;
    if (height > workH) height = workH;  // 768p laptops: keep the Start button on screen
    if (height < SettingsWindowMinHeight()) height = SettingsWindowMinHeight();
    *w = kConfigDlgOuterW;
    *h = height;
    *x = wa.left + (workW - kConfigDlgOuterW) / 2;
    *y = wa.top + (workH - height) / 2;
}

void SwitchToOverlay()
{
    ShutdownBackends();
    DestroyWindow(g_hwnd);

    // Starts tiny: RunOverlayFrame keeps the window exactly around the stats box. A window the
    // size of the screen made the desktop compositor blend the whole screen for every frame.
    const RECT wa = PrimaryWorkArea();
    
    // Always start click-through - we toggle it when CTRL is held
    DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    
    g_hwnd = CreateWindowEx(
        exStyle,
        "FPSHayavite", "FPS Hayavite", WS_POPUP,
        wa.left, wa.top, 32, 32, nullptr, nullptr, g_hInstance, nullptr);

    SetLayeredWindowAttributes(g_hwnd, RGB(0,0,0), 255, LWA_ALPHA);
    // Explorer (not elevated) broadcasts TaskbarCreated when it restarts; UIPI drops it for an
    // elevated window unless allowed. Needed to put the tray icons back.
    ChangeWindowMessageFilterEx(g_hwnd, RegisterWindowMessage(TEXT("TaskbarCreated")), MSGFLT_ALLOW, nullptr);
    MARGINS m = { -1 }; DwmExtendFrameIntoClientArea(g_hwnd, &m);

    InitBackends();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    AddTrayIcon();

    // Game FPS capture (PresentMon)
    StartFpsCapture();

    g_Mode       = MODE_OVERLAY;
    // "Tray icons only": run with the overlay hidden (tray menu / toggle hotkey shows it).
    g_OvlVisible = !(g_Config.trayIcons && g_Config.trayOnly);
}

void SwitchToConfig()
{
    StopFpsCapture();
    RemoveTrayStats();
    RemoveTrayIcon();
    ShutdownBackends();
    DestroyWindow(g_hwnd);

    int cx, cy, cw, ch;
    GetSettingsWindowRect(&cx, &cy, &cw, &ch);
    g_hwnd = CreateWindowEx(0, "FPSHayavite", "FPS Hayavite",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME,
        cx, cy, cw, ch, nullptr, nullptr, g_hInstance, nullptr);

    InitBackends();
    ShowWindow(g_hwnd, SW_SHOW);
    // Opened by hotkey, another program is in front and Windows may refuse to hand over the
    // foreground: raise the window above it either way.
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(g_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetForegroundWindow(g_hwnd);
    g_Mode = MODE_CONFIG;
    g_lastInputMs = NowMs();
}

// ═══════════════════════════════════════════════════════════════════════════
// Rendering
// ═══════════════════════════════════════════════════════════════════════════
double g_lastInputMs = 0.0;

static uint64_t s_presentedHash = 0;
static bool     s_forcePresent = true;

void ForceNextPresent() { s_forcePresent = true; }

double NowMs()
{
    static const double msPerTick = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1000.0 / (double)f.QuadPart;
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * msPerTick;
}

void WaitForWork(double ms)
{
    if (ms <= 0.0) return;
    // The default timer only ticks every ~15.6 ms, too coarse for smooth dragging.
    static const HANDLE timer = [] {
        HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        return h ? h : CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);  // before Windows 10 1803
    }();
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(ms * 10000.0);  // relative, in 100 ns units
    if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
        MsgWaitForMultipleObjectsEx(1, &timer, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    else
        MsgWaitForMultipleObjectsEx(0, nullptr, (DWORD)ms + 1, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}

// FNV-1a over 8-byte words.
static uint64_t HashBytes(uint64_t h, const void* data, size_t size)
{
    const unsigned char* p = static_cast<const unsigned char*>(data);
    for (; size >= 8; p += 8, size -= 8) {
        uint64_t w;
        memcpy(&w, p, 8);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 32;
    }
    for (; size > 0; p++, size--) h = (h ^ *p) * 1099511628211ull;
    return h;
}

static uint64_t HashDrawData(const ImDrawData* dd)
{
    uint64_t h = 14695981039346656037ull;
    h = HashBytes(h, &dd->DisplaySize, sizeof(dd->DisplaySize));
    for (const ImDrawList* dl : dd->CmdLists) {
        h = HashBytes(h, dl->VtxBuffer.Data, (size_t)dl->VtxBuffer.size_in_bytes());
        h = HashBytes(h, dl->IdxBuffer.Data, (size_t)dl->IdxBuffer.size_in_bytes());
        for (const ImDrawCmd& cmd : dl->CmdBuffer) {
            h = HashBytes(h, &cmd.ClipRect, sizeof(cmd.ClipRect));
            h = HashBytes(h, &cmd.ElemCount, sizeof(cmd.ElemCount));
        }
    }
    return h;
}

void Present(float r, float g, float b, float a)
{
    ImGui::Render();
    ImDrawData* dd = ImGui::GetDrawData();

    bool texturesPending = false;  // e.g. a glyph used for the first time
    if (dd->Textures)
        for (const ImTextureData* tex : *dd->Textures)
            if (tex->Status != ImTextureStatus_OK) texturesPending = true;
    const uint64_t hash = HashDrawData(dd);
    if (!s_forcePresent && !texturesPending && hash == s_presentedHash) return;

    const float c[4] = { r, g, b, a };
    g_pd3dDeviceContext->OMSetRenderTargets(1, &g_pRenderTargetView, nullptr);
    g_pd3dDeviceContext->ClearRenderTargetView(g_pRenderTargetView, c);
    ImGui_ImplDX11_RenderDrawData(dd);
    const HRESULT hr = g_pSwapChain->Present(0, 0);
    s_presentedHash = hash;
    s_forcePresent = hr != S_OK;  // occluded: draw again once it can be seen
}

// ═══════════════════════════════════════════════════════════════════════════
// Window procedure
// ═══════════════════════════════════════════════════════════════════════════
LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    static const UINT s_taskbarCreated = RegisterWindowMessage(TEXT("TaskbarCreated"));
    if (msg == s_taskbarCreated && s_taskbarCreated != 0) {
        if (g_Mode == MODE_OVERLAY) {  // Explorer restarted: the tray is empty again
            AddTrayIcon();
            InvalidateTrayStats(true);
        }
        return 0;
    }

    switch (msg)
    {
    case WM_CLOSE:
        if (g_Mode == MODE_CONFIG) g_Running = false;
        return 0;
    case WM_DESTROY:
        return 0;
    case WM_PAINT:
    case WM_SHOWWINDOW:
    case WM_DISPLAYCHANGE:
        ForceNextPresent();
        break;
    case WM_GETMINMAXINFO:
        if (g_Mode == MODE_CONFIG && lParam) {
            MINMAXINFO* mmi = (MINMAXINFO*)lParam;
            mmi->ptMinTrackSize.x = kConfigDlgOuterW;
            mmi->ptMaxTrackSize.x = kConfigDlgOuterW;
            mmi->ptMinTrackSize.y = SettingsWindowMinHeight();
        }
        return 0;
    case WM_EXITSIZEMOVE:
        // Remember the height the user resized the settings window to.
        if (g_Mode == MODE_CONFIG) {
            RECT r{};
            if (GetWindowRect(hWnd, &r) && r.bottom - r.top > 0) {
                g_Config.settingsWindowH = r.bottom - r.top;
                WriteIniInt("App", "settingsWindowH", g_Config.settingsWindowH);
            }
        }
        return 0;
    case WM_SIZE:
        if (g_pd3dDevice && wParam != SIZE_MINIMIZED) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam),
                                        DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
        }
        return 0;
    case WM_TRAYICON:
        if (LOWORD(lParam) == WM_RBUTTONUP) {
            POINT pt; GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            // Show update option if available
            if (g_updateAvailable) {
                char updateText[64];
                snprintf(updateText, sizeof(updateText), "%s", locale::TF("Download Update (%s)", g_latestVersion));
                AppendMenuUtf8(m, MF_STRING, IDM_UPDATE, updateText);
                AppendMenu(m, MF_SEPARATOR, 0, nullptr);
            }
            // Show/Hide toggle based on current visibility
            if (g_OvlVisible)
                AppendMenuUtf8(m, MF_STRING, IDM_HIDE, locale::T("Hide Overlay"));
            else
                AppendMenuUtf8(m, MF_STRING, IDM_SHOW, locale::T("Show Overlay"));
            AppendMenu(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuUtf8(m, MF_STRING, IDM_SETTINGS, locale::T("Settings"));
            AppendMenu(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuUtf8(m, MF_STRING, IDM_EXIT, locale::T("Exit"));
            SetForegroundWindow(hWnd);
            int cmd = TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                     pt.x, pt.y, 0, hWnd, nullptr);
            DestroyMenu(m);
            // Handle the command directly
            switch (cmd) {
                case IDM_UPDATE:
                    ShellExecuteA(nullptr, "open", 
                        "https://github.com/aneeskhan47/fps-overlay/releases/latest",
                        nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                case IDM_SHOW:     g_OvlVisible = true;            break;
                case IDM_HIDE:     g_OvlVisible = false;           break;
                case IDM_SETTINGS: g_Pending = CMD_SHOW_SETTINGS;  break;
                case IDM_EXIT:     g_Pending = CMD_EXIT;           break;
            }
        }
        return 0;
    case WM_CONTEXTMENU:
        // Right-click on overlay window itself - only show if Ctrl is held AND cursor is over overlay
        // This prevents showing our menu when user right-clicked elsewhere
        if (g_Mode == MODE_OVERLAY) {
            bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            POINT pt; GetCursorPos(&pt);
            // Only show menu if Ctrl is held AND cursor is over the overlay
            if (ctrlHeld && PtInRect(&g_overlayBounds, pt)) {
                HMENU m = CreatePopupMenu();
                AppendMenuUtf8(m, MF_STRING, IDM_HIDE, locale::T("Hide Overlay"));
                AppendMenuUtf8(m, MF_STRING, IDM_RESET_POS, locale::T("Reset Position"));
                AppendMenu(m, MF_SEPARATOR, 0, nullptr);
                AppendMenuUtf8(m, MF_STRING, IDM_SETTINGS, locale::T("Settings"));
                AppendMenuUtf8(m, MF_STRING, IDM_EXIT, locale::T("Exit"));
                SetForegroundWindow(hWnd);
                int cmd = TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                         pt.x, pt.y, 0, hWnd, nullptr);
                DestroyMenu(m);
                switch (cmd) {
                    case IDM_HIDE:       g_OvlVisible = false;           break;
                    case IDM_RESET_POS:
                        g_Config.customX = -1.f;
                        g_Config.customY = -1.f;
                        g_overlayForceCornerSnap = true;
                        SaveConfig(g_Config);
                        break;
                    case IDM_SETTINGS: g_Pending = CMD_SHOW_SETTINGS;  break;
                    case IDM_EXIT:     g_Pending = CMD_EXIT;           break;
                }
            }
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
            case IDM_SHOW:     g_OvlVisible = true;            break;
            case IDM_HIDE:     g_OvlVisible = false;           break;
            case IDM_SETTINGS: g_Pending = CMD_SHOW_SETTINGS;  break;
            case IDM_EXIT:     g_Pending = CMD_EXIT;           break;
        }
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}
