// Game FPS capture built on Intel PresentMon's PresentData library (no injection).
//
// PresentData follows every present through the Windows graphics stack (D3D9, DXGI,
// DxgKrnl, Win32k, DWM), so it attributes presents to the right process and swap chain
// for DirectX 9-12, Vulkan and OpenGL alike, and marks presents that failed.
#pragma once

#include "fps/frame_window.h"

#include <cstdint>
#include <vector>

namespace fps {

// Starts the realtime trace session and worker threads. Requires admin (or membership
// in "Performance Log Users"). Returns false if the session could not be started.
bool Start();

// Stops the session and joins the worker threads. Safe to call when not started.
void Stop();

bool IsRunning();

// Process whose frame rate is measured (normally the foreground window's process).
// Changing it discards the previous process's history.
void SetTargetPid(uint32_t pid);

// Drops the current measurement and the lows history (target exited, or "Reset FPS stats").
void Reset();

// History length the 1% / 0.1% lows are computed over (clamped to 5..120 s).
void SetLowsWindowSeconds(int seconds);

// Latest statistics of the target's busiest swap chain (all zero when the target has not
// presented for a while: minimized, loading, paused).
FrameStats GetStats();

// Presents per second over the last second (same as GetStats().fps).
float GetFps();

// The most recent frame times in ms, oldest first, for the frame time graph.
void GetFrameTimeHistory(std::vector<float>& out);

} // namespace fps
