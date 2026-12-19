// Per-frame overlay readings: tracked game process, CPU usage, RAM, and the once-per-second
// sensor polling. Game FPS itself comes from fps::GetFps().
#pragma once

#include <windows.h>

extern DWORD g_lastTargetPid;           // to detect PID change
extern bool  g_etwAvailable;            // FPS capture session running
extern char  g_targetProcessName[768];  // UTF-8: tracked process (exe + description)
extern float g_cpuUsage;                // %
extern float g_ramUsed;                 // GB
extern float g_ramTotal;                // GB

bool StartEtwSession();
void StopEtwSession();

void InitLiveStats();    // seeds the CPU counters and poll timers
void UpdateLiveStats();  // once per overlay frame
