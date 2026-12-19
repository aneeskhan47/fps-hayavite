#include "app/app.h"

AppMode       g_Mode       = MODE_CONFIG;
PendingCmd    g_Pending    = CMD_NONE;
bool          g_Running    = true;
bool          g_OvlVisible = true;

HINSTANCE      g_hInstance = nullptr;
HWND           g_hwnd     = nullptr;
RECT           g_overlayBounds = {0, 0, 0, 0};  // ImGui overlay bounds for hit-testing
bool           g_isDragging = false;            // True when user is dragging the overlay
bool           g_overlayForceCornerSnap = false; // one shot: snap to corner preset (after Reset Position)
bool               g_isAdmin = false;      // running as administrator?

char g_cpuName[256] = "Unknown";
char g_gpuName[256] = "Unknown";
