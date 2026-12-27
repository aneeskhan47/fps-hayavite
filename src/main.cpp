// FPS Hayavite — Lightweight DirectX 11 + ImGui performance monitor
//
// Features:
//   - Real game FPS, frame time and 1% / 0.1% lows via Intel PresentMon's PresentData library
//     Supports: DirectX 9/10/11/12, Vulkan, OpenGL (no injection into games)
//   - GPU stats from native sources (NVML, D3DKMT, PDH — no driver, no .NET), with
//     LibreHardwareMonitor sensors as fallback (NVIDIA, AMD, Intel)
//   - CPU temperature / power / fan / clocks via LibreHardwareMonitor
//   - CPU usage via PDH "% Processor Utility" (matches Task Manager), RAM monitoring
//   - Hardware names (CPU model, GPU model)
//   - Custom hotkey binding
//
// Layout:
//   app/     window + D3D11 + tray (window), PawnIO driver setup (pawnio), update check, shared state
//   config/  OverlayConfig and config.ini persistence
//   core/    pure logic (formatting, sensor-name rules, GPU selection, version parsing) — unit tested
//   stats/   CPU usage, WMI temperature, LHWM scan, GPU / CPU sensors, per-frame live readings
//   fps/     game FPS capture (PresentMon PresentData)
//   gpu/     native GPU telemetry (NVML / D3DKMT / PDH)
//   ui/      theme, shared widgets, settings window, overlay layouts
//   locale/  translations and RTL shaping
//   - System tray integration
//
// Requires: run as Administrator for game FPS capture (PresentMon's trace session needs it)

#include <windows.h>
#include <cstring>
#include <thread>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "app/app.h"
#include "app/pawnio.h"
#include "app/update_checker.h"
#include "app/window.h"
#include "app/tray_stats.h"
#include "config/config.h"
#include "core/key_press.h"
#include "core/startup_task_xml.h"
#include "gpu/gpu_native.h"
#include "locale/locale.h"
#include "stats/cpu_usage.h"
#include "stats/lhwm_scan.h"
#include "stats/live_stats.h"
#include "stats/sensors.h"
#include "stats/system_info.h"
#include "stats/wmi_temp.h"
#include "ui/overlay_window.h"
#include "ui/settings_window.h"
#include "ui/theme.h"
#include "ui/widgets.h"

// Show welcome message on first run
static void ShowWelcomeMessage()
{
    if (HasWelcomeBeenShown()) {
        return;  // Already shown before
    }
    
    MessageBoxW(
        nullptr,
        locale::ToWide(locale::DialogBody(
            "welcome",
            "Welcome to FPS Hayavite!\n\n"
            "For the best experience, it is recommended to disable other FPS overlays:\n\n"
            "  - Steam Overlay (Steam > Settings > In-Game)\n"
            "  - Xbox Game Bar (Windows Settings > Gaming)\n"
            "  - NVIDIA GeForce Experience Overlay/NVIDIA ShadowPlay/NVIDIA App\n"
            "  - AMD Radeon Software Overlay\n"
            "  - Discord Overlay\n\n"
            "This prevents conflicts and ensures accurate FPS readings.\n\n"
            "Enjoy!")).c_str(),
        locale::ToWide(locale::DialogTitle("welcome", "FPS Hayavite")).c_str(),
        MB_OK | MB_ICONINFORMATION | MB_TOPMOST
    );
    
    MarkWelcomeShown();
}

// Settings hotkey: opens the settings from the overlay, starts the overlay from the settings.
static void PollSettingsKey()
{
    static KeyPress key;
    if (g_Config.settingsKey == 0) return;
    const SHORT state = GetAsyncKeyState(g_Config.settingsKey);
    const bool inSettings = g_Mode == MODE_CONFIG;
    const bool blocked = inSettings && (g_listeningFor != 0 || ImGui::GetIO().WantTextInput);
    if (!key.Update((state & 0x8000) != 0, (state & 1) != 0, blocked)) return;
    if (!inSettings)
        g_Pending = CMD_SHOW_SETTINGS;
    else if (g_lhwmInitFinished.load(std::memory_order_acquire))  // like the Start Overlay button
        g_Pending = CMD_START_OVERLAY;
}

// ═══════════════════════════════════════════════════════════════════════════
// WinMain
// ═══════════════════════════════════════════════════════════════════════════
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR cmdLine, int)
{
    g_hInstance = hInst;
    const bool startedAtSignIn = cmdLine && strstr(cmdLine, STARTUP_SWITCH);  // "Start with Windows"

    // ── Load saved configuration ──
    LoadConfig(g_Config);
    locale::Load(g_Config.language);
    locale::ApplyImGuiRtlFlags();

    // ── Check for updates in background ──
    CheckForUpdatesAsync();

    // ── Show welcome message on first run ──
    ShowWelcomeMessage();

    // ── Query hardware ──
    QueryCpuName();

    // ── Register window class with icon ──
    HICON hIcon = LoadIcon(hInst, MAKEINTRESOURCE(1));
    if (!hIcon) hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(wc); wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc; wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = hIcon;
    wc.hIconSm = hIcon;
    wc.lpszClassName = "FPSHayavite";
    RegisterClassEx(&wc);

    // ── Config window (fixed width; vertically resizable via WM_GETMINMAXINFO) ──
    int cx, cy, cw, ch;
    GetSettingsWindowRect(&cx, &cy, &cw, &ch);
    g_hwnd = CreateWindowEx(0, wc.lpszClassName, "FPS Hayavite",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME,
        cx, cy, cw, ch, nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) return 1;

    // ── Check admin privileges (app should always run as admin via manifest) ──
    g_isAdmin = IsRunningAsAdmin();

    if (!CreateDeviceD3D(g_hwnd)) {
        MessageBoxW(g_hwnd,
            locale::ToWide(locale::DialogBody("directx_init_failed", "DirectX 11 initialisation failed.")).c_str(),
            locale::ToWide(locale::DialogTitle("directx_init_failed", "FPS Hayavite")).c_str(),
            MB_OK | MB_ICONERROR);
        CleanupDeviceD3D(); return 1;
    }

    // Get GPU name from DXGI adapter (fallback if no GPU list is available)
    QueryGpuName();

    // PawnIO is required: install/update (or exit) before LHWM
    EnforcePawnIOOrExit();

    // Native GPU list + telemetry (NVML / D3DKMT / PDH) — ready before LHWM finishes loading
    InitNativeGpus();
    
    // LibreHardwareMonitor init can take several seconds — run it on a detached thread
    // so the settings UI appears immediately. The main loop applies the scan (ApplyLhwmScan)
    // and then sets g_lhwmInitFinished.
    g_lhwmAvailable = false;
    g_lhwmInitFinished.store(false, std::memory_order_relaxed);
    g_lhwmScanReady.store(false, std::memory_order_relaxed);
    std::thread(LhwmBackgroundInitThread).detach();
    
    // Try WMI for CPU temperature as fallback (LHWM may enable CPU temp when init completes)
    g_cpuTempAvailable = InitWMI();
    if (g_cpuTempAvailable) {
        float testTemp = QueryCpuTemperature();
        g_cpuTempAvailable = (testTemp > 0.0f && testTemp < 150.0f);
    }

    // Show config window (unless the overlay starts right away)
    const bool startOverlayNow = g_Config.autoStart || startedAtSignIn;
    if (!startOverlayNow) {
        ShowWindow(g_hwnd, SW_SHOW);
        UpdateWindow(g_hwnd);
    }

    // ── ImGui context (lives for the whole app) ──
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr;

    LoadAppFonts();

    ApplyStyle();
    locale::ApplyImGuiRtlFlags();
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
    InitHeaderIconTextures();
    g_fontsNeedReload = false;

    // ── Timing / CPU counters ──
    InitLiveStats();


    // ── Auto-start overlay if enabled ──
    if (startOverlayNow) {
        g_Pending = CMD_START_OVERLAY;
    }

    // ── Main loop ──
    MSG msg = {};
    while (g_Running)
    {
        PollSettingsKey();
        if (g_Pending == CMD_START_OVERLAY) { g_Pending = CMD_NONE; SwitchToOverlay(); }
        if (g_Pending == CMD_SHOW_SETTINGS) { g_Pending = CMD_NONE; SwitchToConfig();  }
        if (g_Pending == CMD_EXIT)          { g_Running = false; break; }

        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            g_lastInputMs = NowMs();
            TranslateMessage(&msg); DispatchMessage(&msg);
            if (msg.message == WM_QUIT) g_Running = false;
        }
        if (!g_Running) break;

        if (g_fontsNeedReload) {
            ImGui_ImplDX11_InvalidateDeviceObjects();
            LoadAppFonts();
            ImGui_ImplDX11_CreateDeviceObjects();
            locale::ApplyImGuiRtlFlags();
            g_fontsNeedReload = false;
        }

        // Sample the GPU only while something shows it: polling can keep a laptop's GPU awake.
        gpu::SetSampling(g_Mode == MODE_OVERLAY && (g_OvlVisible || g_Config.trayIcons),
                         g_Config.showGpuCoreFreq || g_Config.TrayWants(TRAY_GPU_CLOCK),
                         g_Config.statsIntervalSec * 1000);

        // Latest native GPU readings (cheap copy; sampled on the gpu_native thread)
        g_gpuNative = gpu::GetSample();

        static bool s_appliedLhwmCpuTempLift = false;
        if (g_lhwmScanReady.load(std::memory_order_acquire) && !s_appliedLhwmCpuTempLift) {
            s_appliedLhwmCpuTempLift = true;
            ApplyLhwmScan();
            if (g_lhwmAvailable && !g_lhwmCpuTempPath.empty())
                g_cpuTempAvailable = true;
        }

        if (g_Mode == MODE_CONFIG)
            RunSettingsFrame();
        else
            RunOverlayFrame();
    }

    // ═══ Cleanup ═══
    SaveConfig(g_Config);  // Save settings before exit
    StopFpsCapture();
    if (g_Mode == MODE_OVERLAY) { RemoveTrayStats(); RemoveTrayIcon(); }
    ReleaseHeaderIconTextures();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    DestroyWindow(g_hwnd);
    UnregisterClass("FPSHayavite", g_hInstance);
    ShutdownWMI();
    ShutdownCpuUsage();
    gpu::Shutdown();

    return 0;
}
