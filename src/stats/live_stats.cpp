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

    // ── Periodic metrics (every statsIntervalSec, clocks twice as often) ──
    // Skip ALL stats reading while dragging for maximum smoothness (values stay cached)
    auto now = Clock::now();
    const float interval = (float)g_Config.statsIntervalSec - 0.05f;  // frames come every ~0.1 s
    static bool firstReading = true;

    if (!g_isDragging) {
        float cpuElapsed = std::chrono::duration<float>(now - lastCpuTime).count();
        if (cpuElapsed >= interval) {
            g_cpuUsage = GetCpuUsage();
            // CPU temp: WMI only when LHWM has none (LHWM is read on its own interval below)
            if (!(g_lhwmAvailable && !g_lhwmCpuTempPath.empty()) && g_cpuTempAvailable && (g_Config.showCpuTemp || g_Config.TrayWants(TRAY_CPU_TEMP))) {
                g_cpuTemp = QueryCpuTemperature();
            }
            ReadBattery();
            lastCpuTime = now;
        }

        float gpuElapsed = std::chrono::duration<float>(now - lastGpuTime).count();
        if (gpuElapsed >= interval) {
            // GPU from native sources with LHWM fallback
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

        // CPU sensors from LHWM, on their own interval
        static Clock::time_point lastLhwmTime;  // epoch: read as soon as LHWM is ready
        if (g_lhwmAvailable &&
            std::chrono::duration<float>(now - lastLhwmTime).count() >= (float)g_Config.lhwmIntervalSec - 0.05f) {
            lastLhwmTime = now;
            PollLHWMStats();
            if (!g_lhwmCpuTempPath.empty()) g_cpuTemp = g_lhwmCpuTemp;
        }

        // ── RAM ──
        if (firstReading || cpuElapsed >= interval) {
            MEMORYSTATUSEX mem = {}; mem.dwLength = sizeof(mem);
            GlobalMemoryStatusEx(&mem);
            g_ramUsed  = (float)(mem.ullTotalPhys - mem.ullAvailPhys) / (1024.f*1024.f*1024.f);
            g_ramTotal = (float)(mem.ullTotalPhys)                    / (1024.f*1024.f*1024.f);
            firstReading = false;
        }

        static auto lastClkPoll = Clock::now();
        float clkDt = std::chrono::duration<float>(now - lastClkPoll).count();
        if (clkDt >= (float)g_Config.statsIntervalSec * 0.5f - 0.05f) {
            lastClkPoll = now;
            PollClockSensors();
        }
    }
}
