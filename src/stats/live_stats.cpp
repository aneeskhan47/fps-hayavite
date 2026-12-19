#include "stats/live_stats.h"

#include "app/app.h"
#include "app/window.h"
#include "app/update_checker.h"
#include "config/config.h"
#include "fps/fps_tracker.h"
#include "stats/cpu_usage.h"
#include "stats/sensors.h"
#include "stats/system_info.h"
#include "stats/wmi_temp.h"

#include <chrono>

DWORD g_lastTargetPid = 0;
bool  g_fpsCaptureRunning = false;
char  g_targetProcessName[768] = "";
float g_cpuUsage = 0.0f;
float g_ramUsed  = 0.0f;
float g_ramTotal = 1.0f;
BatteryReading g_battery;
fps::FrameStats g_frameStats;
std::vector<float> g_frameTimes;

using Clock = std::chrono::high_resolution_clock;
static Clock::time_point lastCpuTime;
static Clock::time_point lastGpuTime;

// ═══════════════════════════════════════════════════════════════════════════
// Game frame capture — PresentMon PresentData (see src/fps/fps_tracker.*)
// ═══════════════════════════════════════════════════════════════════════════
bool StartFpsCapture()
{
    fps::SetLowsWindowSeconds(g_Config.lowsWindowSec);
    g_fpsCaptureRunning = fps::Start();
    return g_fpsCaptureRunning;
}

void StopFpsCapture()
{
    fps::Stop();
    g_fpsCaptureRunning = false;
    g_frameStats = {};
    g_frameTimes.clear();
}

static void ReadBattery()
{
    SYSTEM_POWER_STATUS ps = {};
    g_battery = GetSystemPowerStatus(&ps)
        ? ParsePowerStatus(ps.ACLineStatus, ps.BatteryFlag, ps.BatteryLifePercent)
        : BatteryReading{};
}

void InitLiveStats()
{
    ReadBattery();
    lastCpuTime = Clock::now();
    lastGpuTime = lastCpuTime;
    g_cpuUsage = 0;
    GetCpuUsage(); // seed
}

void UpdateLiveStats()
{
    // ── Update target PID (foreground window's process) ──
    HWND fg = GetForegroundWindow();
    DWORD currentPid = 0;
    if (fg && fg != g_hwnd) {
        GetWindowThreadProcessId(fg, &currentPid);
        fps::SetTargetPid(currentPid);
    }
    
    // ── Reset FPS when target app changes or closes ──
    if (currentPid != g_lastTargetPid) {
        fps::Reset();
        g_lastTargetPid = currentPid;
        // Update process name
        GetProcessName(currentPid, g_targetProcessName, sizeof(g_targetProcessName));
    }
    // Also check if the process is still alive
    if (g_lastTargetPid != 0) {
        HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, g_lastTargetPid);
        if (hProc) {
            DWORD exitCode = 0;
            if (GetExitCodeProcess(hProc, &exitCode) && exitCode != STILL_ACTIVE) {
                fps::Reset();
                g_lastTargetPid = 0;
            }
            CloseHandle(hProc);
        } else {
            // Process no longer exists
            fps::Reset();
            g_lastTargetPid = 0;
        }
    }

    // ── Game frame statistics (computed on the capture thread) ──
    g_frameStats = fps::GetStats();
    if (g_Config.showFrameGraph) fps::GetFrameTimeHistory(g_frameTimes);

    // ── Periodic metrics (once/sec) ──
    // Skip ALL stats reading while dragging for maximum smoothness (values stay cached)
    auto now = Clock::now();

    if (!g_isDragging) {
        float cpuElapsed = std::chrono::duration<float>(now - lastCpuTime).count();
        if (cpuElapsed >= 1.0f) {
            g_cpuUsage = GetCpuUsage();
            // Poll CPU temp - prefer LHWM over WMI
            if (g_lhwmAvailable && !g_lhwmCpuTempPath.empty()) {
                g_cpuTemp = g_lhwmCpuTemp;
            } else if (g_cpuTempAvailable) {
                g_cpuTemp = QueryCpuTemperature();
            }
            ReadBattery();
            lastCpuTime = now;
        }

        float gpuElapsed = std::chrono::duration<float>(now - lastGpuTime).count();
        if (gpuElapsed >= 1.0f) {
            // CPU sensors from LHWM; GPU from native sources with LHWM fallback
            PollLHWMStats();
            PollGpuStats();
            PollOtherGpus();
            lastGpuTime = now;
            
            // Update tray tooltip if update check completed
            static bool tooltipUpdated = false;
            if (g_updateCheckDone && !tooltipUpdated) {
                UpdateTrayTooltip();
                tooltipUpdated = true;
            }
        }

        // ── RAM ──
        MEMORYSTATUSEX mem = {}; mem.dwLength = sizeof(mem);
        GlobalMemoryStatusEx(&mem);
        g_ramUsed  = (float)(mem.ullTotalPhys - mem.ullAvailPhys) / (1024.f*1024.f*1024.f);
        g_ramTotal = (float)(mem.ullTotalPhys)                    / (1024.f*1024.f*1024.f);

        static auto lastClkPoll = Clock::now();
        float clkDt = std::chrono::duration<float>(now - lastClkPoll).count();
        if (clkDt >= 0.12f) {
            lastClkPoll = now;
            PollClockSensors();
        }
    }
}
