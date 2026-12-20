// Admin check, CPU / GPU names and the tracked process name.
#pragma once

#include <windows.h>
#include <cstddef>

bool IsRunningAsAdmin();
void QueryCpuName();   // -> g_cpuName
void QueryGpuName();   // -> g_gpuName (adapter of the D3D11 device)
// "game.exe (File Description)" in UTF-8, empty if the process cannot be opened.
void GetProcessName(DWORD pid, char* outName, size_t maxLen);
