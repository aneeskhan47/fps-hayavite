// Game FPS capture built on Intel PresentMon's PresentData library (ETW, no injection).
//
// PresentData follows every present through the Windows graphics stack (D3D9, DXGI,
// DxgKrnl, Win32k, DWM), so it attributes presents to the right process and swap chain
// for DirectX 9-12, Vulkan and OpenGL alike, and marks presents that failed.
#pragma once

#include <cstdint>

namespace fps {

// Starts the realtime ETW session and worker threads. Requires admin (or membership
// in "Performance Log Users"). Returns false if the session could not be started.
bool Start();

// Stops the session and joins the worker threads. Safe to call when not started.
void Stop();

bool IsRunning();

// Process whose frame rate is measured (normally the foreground window's process).
// Changing it discards the previous process's history.
void SetTargetPid(uint32_t pid);

// Drops the current measurement (e.g. the target process exited).
void Reset();

// Presents per second of the target's busiest swap chain over the last second.
// Returns 0 when the target has not presented for a while (minimized, loading, paused).
float GetFps();

} // namespace fps
