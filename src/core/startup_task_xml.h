// Task Scheduler definition behind "Start with Windows" (no system calls, unit tested).
#pragma once

#include <string>

// Command line switch the task passes: go straight to the overlay.
#define STARTUP_SWITCH "--startup"

// userSid: the account whose sign-in starts the app. exePath: full path of FPSHayavite.exe.
std::wstring BuildStartupTaskXml(const std::wstring& userSid, const std::wstring& exePath);
