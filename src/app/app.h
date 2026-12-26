// App-wide constants and state shared by the window, settings UI and overlay.
#pragma once

#include <windows.h>

#define WM_TRAYICON   (WM_USER + 1)
#define IDM_SETTINGS  1001
#define IDM_EXIT      1002
#define IDM_SHOW      1003
#define IDM_HIDE      1004
#define IDM_UPDATE    1005
#define IDM_RESET_POS 1006

// Current version
#define APP_VERSION "v2.0.1-test1"

// Settings window: fixed outer width (px), vertical resize minimum outer height
static const int kConfigDlgOuterW = 680;
static const int kConfigDlgMinOuterH = 560;
static const int kConfigDlgDefaultOuterH = 820;
static const float kSettingsSidebarW = 168.f;

// PawnIO installer resource ID (embedded executable)
#define IDR_PAWNIO_SETUP 101
#define IDR_GITHUB_ICON  102
#define IDR_KOFI_ICON    103

enum AppMode    { MODE_CONFIG, MODE_OVERLAY };
enum PendingCmd { CMD_NONE, CMD_START_OVERLAY, CMD_SHOW_SETTINGS, CMD_EXIT };

extern AppMode    g_Mode;
extern PendingCmd g_Pending;     // command for the main loop (start overlay, settings, exit)
extern bool       g_Running;
extern bool       g_OvlVisible;

extern HINSTANCE g_hInstance;
extern HWND      g_hwnd;
extern RECT      g_overlayBounds;          // ImGui overlay bounds for hit-testing
extern bool      g_isDragging;             // True when user is dragging the overlay
extern bool      g_overlayForceCornerSnap; // one shot: redraw at the corner preset now (Reset Position)
extern bool      g_isAdmin;                // running as administrator?

// ── Hardware info ──
extern char g_cpuName[256];
extern char g_gpuName[256];
