// Background check of the latest GitHub release.
#pragma once

#include <atomic>

extern std::atomic<bool> g_updateAvailable;
extern std::atomic<bool> g_updateCheckDone;
extern char g_latestVersion[32];

void CheckForUpdatesAsync();
