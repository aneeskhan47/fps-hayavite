// The app window: D3D11 device / swap chain, tray icon, switching between the settings window
// and the click-through overlay window, and the window procedure.
#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>

extern ID3D11Device*           g_pd3dDevice;
extern ID3D11DeviceContext*    g_pd3dDeviceContext;
extern IDXGISwapChain*         g_pSwapChain;
extern ID3D11RenderTargetView* g_pRenderTargetView;

bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();

void AddTrayIcon();
void RemoveTrayIcon();
void UpdateTrayTooltip();

void ShutdownBackends();
void InitBackends();
void SetClickThrough(bool enable);  // toggle click-through on the overlay window
// Moves the overlay back to the top of the topmost band (see window.cpp).
void BringOverlayToTop();
// Settings window placement: the saved height (or 820 px) clamped to the primary work area,
// centred in it.
void GetSettingsWindowRect(int* x, int* y, int* w, int* h);
int  SettingsWindowMinHeight();
void SwitchToOverlay();
void SwitchToConfig();

// ImGui::Render + clear + present (no VSync while the overlay is dragged).
void Present(float r, float g, float b, float a);

void AppendMenuUtf8(HMENU m, UINT flags, UINT_PTR id, const char* utf8);

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
