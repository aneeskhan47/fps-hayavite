// "Start with Windows": a Task Scheduler task that starts this exe, elevated, at sign-in.
#pragma once

// True when the task exists, is enabled and starts this very exe (not a copy elsewhere).
bool IsStartWithWindowsEnabled();
// Creates or removes the task. False when Task Scheduler refused.
bool SetStartWithWindows(bool enable);
