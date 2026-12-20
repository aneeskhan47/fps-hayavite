// Per-frame overlay readings: tracked game process, CPU usage, RAM, and the once-per-second
// sensor polling, and the game frame statistics from the PresentMon capture (src/fps).
#pragma once

#include <windows.h>

#include "core/stats_logic.h"
#include "fps/frame_window.h"

#include <vector>

extern DWORD g_lastTargetPid;           // to detect PID change
extern bool  g_fpsCaptureRunning;       // PresentMon capture session running (needs admin)
extern char  g_targetProcessName[768];  // UTF-8: tracked process (exe + description)
extern float g_cpuUsage;                // %
extern float g_ramUsed;                 // GB
extern float g_ramTotal;                // GB
extern BatteryReading g_battery;          // laptop battery (refreshed once per second)
extern fps::FrameStats g_frameStats;     // game FPS, frame time, 1% / 0.1% lows
extern std::vector<float> g_frameTimes; // recent frame times (ms) for the graph

bool StartFpsCapture();  // starts PresentMon capture (applies the lows window from g_Config)
void StopFpsCapture();

void InitLiveStats();    // seeds the CPU counters and poll timers
void UpdateLiveStats();  // once per overlay frame
