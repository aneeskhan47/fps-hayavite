#include "ui/overlay_window.h"

#include "app/tray_stats.h"

#include "app/app.h"
#include "app/window.h"
#include "config/config.h"
#include "core/format.h"
#include "fps/fps_tracker.h"
#include "locale/locale.h"
#include "stats/live_stats.h"
#include "stats/sensors.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <cmath>
#include <cstdio>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

static void FormatOverlayTime(const OverlayConfig& cfg, char* out, size_t outLen)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    FormatClockTime(st.wHour, st.wMinute, st.wSecond, cfg.timeFormat == TIME_FORMAT_12H,
                    cfg.timeShowSeconds, locale::T("AM"), locale::T("PM"), out, outLen);
}

// Readings and state a layout draws from.
struct OverlayLayoutCtx {
    float ovSc;      // overlay scale (overlayScale / 100)
    bool  ctrlHeld;  // CTRL interaction mode (drag / menu)
    float gameFps;
    float cpuUsage;
    float ramUsed;
    float ramTotal;
    const fps::FrameStats* frames;  // FPS, frame time, 1% / 0.1% lows
};

static bool HaveFrames(const OverlayLayoutCtx& c)
{
    return g_fpsCaptureRunning && c.frames->fps > 0.f;
}

static const ImVec4 kNoValueCol(.50f, .50f, .55f, 1.f);

// Frame time graph (ms, newest on the right). The scale follows the slowest recent frame so
// stutter spikes stand out; a flat line means even frame pacing.
static void DrawFrameTimeGraph(const char* id, ImVec2 size)
{
    const std::vector<float>& ft = g_frameTimes;
    float maxMs = 0.f;
    for (float v : ft) if (v > maxMs) maxMs = v;
    const float scaleMax = maxMs > 0.f ? maxMs * 1.15f : 33.4f;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.f, 2.f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.25f * g_Config.textOpacity / 100.f));
    ImGui::PushStyleColor(ImGuiCol_PlotLines, OvColV(ThemeCol(g_Config.theme.graph)));
    const float dummy = 0.f;
    ImGui::PlotLines(id, ft.empty() ? &dummy : ft.data(), ft.empty() ? 1 : (int)ft.size(), 0,
                     nullptr, 0.f, scaleMax, size);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
}

// "1%  97   0.1%  85" with each value in its FPS tier color; `labelCol` for the labels.
static void DrawLowsInline(const OverlayLayoutCtx& c, const ImVec4& labelCol, float gap, const char* sep)
{
    const bool have = HaveFrames(c) && c.frames->low1Fps > 0.f;
    ImGui::TextColored(OvColV(labelCol), "1%%");
    ImGui::SameLine(0, gap);
    if (have) ImGui::TextColored(OvColV(ColorByFps(c.frames->low1Fps)), "%.0f", c.frames->low1Fps);
    else      ImGui::TextColored(OvColV(kNoValueCol), "---");
    ImGui::SameLine(0, gap);
    if (sep && sep[0]) { ImGui::TextColored(OvColV(kNoValueCol), "%s", sep); ImGui::SameLine(0, gap); }
    ImGui::TextColored(OvColV(labelCol), "0.1%%");
    ImGui::SameLine(0, gap);
    if (have) ImGui::TextColored(OvColV(ColorByFps(c.frames->low01Fps)), "%.0f", c.frames->low01Fps);
    else      ImGui::TextColored(OvColV(kNoValueCol), "---");
}

// RAM / VRAM in the compact layouts (horizontal, Steam): "RAM 45% 7.2/16G", "RAM 45%" or
// "RAM 7.2/16G" depending on MEM_SHOW_*.
static void DrawMemoryCompact(const char* bothFmt, const char* pctFmt, const char* gbFmt,
                              float used, float total, int mode)
{
    const float pct = total > 0.f ? used / total * 100.f : 0.f;
    const ImVec4 col = OvColV(ColorByLoad(pct));
    if (mode == MEM_SHOW_PERCENT)  ImGui::TextColored(col, "%s", locale::TF(pctFmt, pct));
    else if (mode == MEM_SHOW_GB)  ImGui::TextColored(col, "%s", locale::TF(gbFmt, used, total));
    else                           ImGui::TextColored(col, "%s", locale::TF(bothFmt, pct, used, total));
}

// RAM / VRAM row in the vertical layout: "RAM  45%  7.2 / 15.9 GB" (or percent / GB only).
static void DrawMemoryVertical(const char* pctFmt, const char* label, float used, float total,
                               int mode, const char* gbFmt)
{
    const float pct = total > 0.f ? used / total * 100.f : 0.f;
    if (mode == MEM_SHOW_GB) {
        ImGui::TextColored(OvColV(ColorByLoad(pct)), "%s", locale::T(label));
        ImGui::SameLine();
        ImGui::TextColored(OvColV(ColorByLoad(pct)), gbFmt, used, total);
        return;
    }
    ImGui::TextColored(OvColV(ColorByLoad(pct)), "%s", locale::TF(pctFmt, pct));
    if (mode == MEM_SHOW_BOTH) {
        ImGui::SameLine();
        ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.normal)), gbFmt, used, total);
    }
}

// Extra GPUs (GPU page), labelled GPU2, GPU3, ... after the selected GPU. Usage and temperature
// always (when available), VRAM when "GPU VRAM Usage" is on, in the chosen memory format.
static void DrawOtherGpuTempValue(const OtherGpuStats& g)
{
    ImGui::TextColored(OvColV(ColorByTemp(g.tempC, true)), "%.0f\xC2\xB0%s",
                       ToDisplayTemp(g.tempC, g_Config.useFahrenheit), g_Config.useFahrenheit ? "F" : "C");
}

// Compact layouts: "GPU2 12% 45°C VRAM 8% 0.6/8G". sep draws the separator before each GPU.
template <typename SepFn>
static void DrawOtherGpusCompact(const ImVec4& labelCol, float gap, SepFn sep)
{
    int n = 2;
    for (const OtherGpuStats& g : g_otherGpus) {
        sep();
        ImGui::TextColored(OvColV(labelCol), "GPU%d", n++);
        if (g.usage >= 0.f) {
            ImGui::SameLine(0, gap);
            ImGui::TextColored(OvColV(ColorByLoad(g.usage)), "%.0f%%", g.usage);
        }
        if (g.tempC > 0.f) {
            ImGui::SameLine(0, gap);
            DrawOtherGpuTempValue(g);
        }
        if (g_Config.showVRAM && g.vramTotalGB > 0.f && g.vramUsedGB >= 0.f) {
            ImGui::SameLine(0, gap);
            DrawMemoryCompact("VRAM %.0f%% %.1f/%.0fG", "VRAM %.0f%%", "VRAM %.1f/%.0fG", g.vramUsedGB,
                              g.vramTotalGB, g_Config.vramDisplay);
        }
        if (g.usage < 0.f && g.tempC <= 0.f) {
            ImGui::SameLine(0, gap);
            ImGui::TextColored(OvColV(kNoValueCol), "---");
        }
    }
}

static bool WantBattery()
{
    return g_Config.showBattery && g_battery.present && g_battery.percent >= 0;
}

static ImVec4 BatteryCol(const BatteryReading& b)
{
    if (b.charging)        return ThemeCol(g_Config.theme.good);
    if (b.percent <= 15)   return ThemeCol(g_Config.theme.critical);
    if (b.percent <= 30)   return ThemeCol(g_Config.theme.warn);
    return ThemeCol(g_Config.theme.normal);
}

// "AC" / "charging" after the battery percentage while plugged in.
static void DrawBatteryPlugSuffix(float gap)
{
    if (!g_battery.pluggedIn) return;
    ImGui::SameLine(0, gap);
    ImGui::TextColored(OvColV(kNoValueCol), "%s", locale::T(g_battery.charging ? "charging" : "AC"));
}
// ═══════════════════════════════════════════════════════════════════════════
// STEAM-LIKE BAR (same stats as horizontal: FPS, CPU+temp, GPU+temp, VRAM/RAM, process line)
// ═══════════════════════════════════════════════════════════════════════════
static void DrawSteamLayout(const OverlayLayoutCtx& c)
{
    const float ovSc     = c.ovSc;
    const bool  ctrlHeld = c.ctrlHeld;
    const float gameFps  = c.gameFps;
    const float cpuUsage = c.cpuUsage;
    const float ramUsed  = c.ramUsed;
    const float ramTotal = c.ramTotal;
    (void)ovSc; (void)ctrlHeld; (void)gameFps; (void)cpuUsage; (void)ramUsed; (void)ramTotal;

    const float ss = ovSc;
    const float hs = 4.f * ss;
    const float hsTight = 3.f * ss;

    const ImVec4 labFps = ThemeCol(g_Config.theme.labelFps);  // Steam-style labels (Colors page)
    const ImVec4 labCpu = ThemeCol(g_Config.theme.labelCpu);
    const ImVec4 labGpu = ThemeCol(g_Config.theme.labelGpu);
    const ImVec4 sepC(0.55f, 0.55f, 0.58f, 1.f);

    const bool showProcLine = g_Config.showFPS && g_Config.showProcessName && g_targetProcessName[0];
    const bool showTimeLine = g_Config.showTime;
    const bool showMetaLine = showProcLine || showTimeLine;
    const float lineH = ImGui::GetTextLineHeightWithSpacing();

    ImGui::SetWindowFontScale(1.0f * ss);

    bool needSep = false;

    if (g_Config.showFPS) {
        ImGui::TextColored(OvColV(labFps), "%s", locale::T("FPS"));
        ImGui::SameLine(0, hsTight);
        if (HaveFrames(c))
            ImGui::TextColored(OvColV(ColorByFps(gameFps)), "%.0f", gameFps);
        else
            ImGui::TextColored(OvColV(kNoValueCol), "---");
        if (g_Config.showFrameTime) {
            ImGui::SameLine(0, hs);
            ImGui::TextColored(OvColV(labFps), "FT");
            ImGui::SameLine(0, hsTight);
            if (HaveFrames(c))
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.normal)), "%.1fms", c.frames->frameTimeMs);
            else
                ImGui::TextColored(OvColV(kNoValueCol), "---");
        }
        if (g_Config.showLows) {
            ImGui::SameLine(0, hs);
            DrawLowsInline(c, labFps, hsTight, nullptr);
        }
        if (g_Config.showFrameGraph) {
            ImGui::SameLine(0, hs);
            DrawFrameTimeGraph("##st_ft", ImVec2(60.f * ss, lineH - 4.f * ss));
        }
        needSep = true;
    }

    const bool wantCpuHzSt  = g_Config.showCpuFreq && g_Config.cpuFreqPath[0] && g_lhwmAvailable;
    const bool wantCpuPwrSt = g_Config.showCpuPower && !g_lhwmCpuPowerPath.empty() && g_lhwmAvailable;
    const bool wantCpuFanSt = g_Config.showCpuFan && !g_lhwmCpuFanPath.empty() && g_lhwmAvailable;
    if (g_Config.showCpuUsage || g_Config.showCpuTemp || wantCpuHzSt || wantCpuPwrSt || wantCpuFanSt) {
        if (needSep) {
            ImGui::SameLine(0, hs);
            ImGui::TextColored(OvColV(sepC), "|");
            ImGui::SameLine(0, hs);
        }
        ImGui::TextColored(OvColV(labCpu), "%s", locale::T("CPU"));
        ImGui::SameLine(0, hsTight);
        bool anyCpuSteam = false;
        if (g_Config.showCpuUsage) {
            ImGui::TextColored(OvColV(ColorByLoad(cpuUsage)), "%.0f%%", cpuUsage);
            anyCpuSteam = true;
        }
        if (g_Config.showCpuTemp) {
            if (g_cpuTempAvailable && g_cpuTemp > 0) {
                if (anyCpuSteam) ImGui::SameLine(0, 2.f * ss);
                float dispTemp = ToDisplayTemp(g_cpuTemp, g_Config.useFahrenheit);
                ImVec4 tc = ColorByTemp(g_cpuTemp, false);
                ImGui::TextColored(OvColV(tc), "%s%.0f\xC2\xB0%s", anyCpuSteam ? " " : "", dispTemp,
                                   g_Config.useFahrenheit ? "F" : "C");
                anyCpuSteam = true;
            } else if (!g_Config.showCpuUsage) {
                ImGui::TextColored(OvColV(ImVec4(.50f, .50f, .55f, 1.f)), "---");
                anyCpuSteam = true;
            }
        }
        if (wantCpuHzSt) {
            if (anyCpuSteam) {
                ImGui::SameLine(0, hsTight);
                ImGui::TextColored(OvColV(sepC), "|");
                ImGui::SameLine(0, hsTight);
            }
            InlineFreqSparkMHz("##st_cpu", g_cpuSpark, g_cpuSparkN, g_cpuClockMHz,
                               ImVec2(38.f * ss, 11.f * ss), 5.f * ss, ImVec4(.75f, .75f, .78f, 1.f));
        }
        if (wantCpuPwrSt && g_cpuPower > 0.f) {
            if (anyCpuSteam) {
                ImGui::SameLine(0, hsTight);
                ImGui::TextColored(OvColV(sepC), "|");
                ImGui::SameLine(0, hsTight);
            }
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.power)), "%s", locale::TF("%.0fW", g_cpuPower));
        }
        if (wantCpuFanSt) {
            if (anyCpuSteam) {
                ImGui::SameLine(0, hsTight);
                ImGui::TextColored(OvColV(sepC), "|");
                ImGui::SameLine(0, hsTight);
            }
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.fan)), "%s", locale::TF("%.0frpm", g_cpuFanRpm));
        }
        needSep = true;
    }

    const bool wantGpuHzSt  = g_Config.showGpuCoreFreq && GpuClockAvailable();
    const bool wantGpuPwrSt = g_Config.showGpuPower && GpuPowerAvailable();
    const bool wantGpuFanSt = g_Config.showGpuFan && GpuFanAvailable();
    if (g_Config.showGpuUsage || g_Config.showGpuTemp || wantGpuHzSt || wantGpuPwrSt || wantGpuFanSt) {
        if (needSep) {
            ImGui::SameLine(0, hs);
            ImGui::TextColored(OvColV(sepC), "|");
            ImGui::SameLine(0, hs);
        }
        float dispGpuLoad = g_gpuUsage;
        float dispGpuTemp = g_gpuTemp;
        bool hasGpuData = GpuStatsAvailable();
        ImGui::TextColored(OvColV(labGpu), "%s", locale::T("GPU"));
        ImGui::SameLine(0, hsTight);
        if (hasGpuData) {
            bool anyGpuSteam = false;
            if (g_Config.showGpuUsage) {
                ImGui::TextColored(OvColV(ColorByLoad(dispGpuLoad)), "%.0f%%", dispGpuLoad);
                anyGpuSteam = true;
            }
            if (g_Config.showGpuTemp) {
                if (dispGpuTemp > 0) {
                    if (anyGpuSteam) ImGui::SameLine(0, 2.f * ss);
                    float dispTemp = ToDisplayTemp(dispGpuTemp, g_Config.useFahrenheit);
                    ImVec4 tc = ColorByTemp(dispGpuTemp, true);
                    ImGui::TextColored(OvColV(tc), "%s%.0f\xC2\xB0%s", anyGpuSteam ? " " : "", dispTemp,
                                       g_Config.useFahrenheit ? "F" : "C");
                    anyGpuSteam = true;
                } else if (!g_Config.showGpuUsage) {
                    ImGui::TextColored(OvColV(ImVec4(.50f, .50f, .55f, 1.f)), "---");
                    anyGpuSteam = true;
                }
            }
            if (wantGpuHzSt) {
                if (anyGpuSteam) {
                    ImGui::SameLine(0, hsTight);
                    ImGui::TextColored(OvColV(sepC), "|");
                    ImGui::SameLine(0, hsTight);
                }
                InlineFreqSparkMHz("##st_gpu", g_gpuSpark, g_gpuSparkN, g_gpuCoreClockMHz,
                                   ImVec2(38.f * ss, 11.f * ss), 5.f * ss, ImVec4(.75f, .75f, .78f, 1.f));
            }
            if (wantGpuPwrSt && g_gpuPower > 0.f) {
                if (anyGpuSteam) {
                    ImGui::SameLine(0, hsTight);
                    ImGui::TextColored(OvColV(sepC), "|");
                    ImGui::SameLine(0, hsTight);
                }
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.power)), "%s", locale::TF("%.0fW", g_gpuPower));
            }
            if (wantGpuFanSt) {
                if (anyGpuSteam) {
                    ImGui::SameLine(0, hsTight);
                    ImGui::TextColored(OvColV(sepC), "|");
                    ImGui::SameLine(0, hsTight);
                }
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.fan)), "%s", locale::TF("%.0frpm", g_gpuFanRpm));
            }
        } else {
            ImGui::TextColored(OvColV(ImVec4(.50f, .50f, .55f, 1.f)), "N/A");
        }
        needSep = true;
    }

    if (g_Config.showVRAM) {
        float dispVramUsed = g_vramUsed;
        float dispVramTotal = g_vramTotal;
        if (dispVramTotal > 0.f) {
            if (needSep) {
                ImGui::SameLine(0, hs);
                ImGui::TextColored(OvColV(sepC), "|");
                ImGui::SameLine(0, hs);
            }
            DrawMemoryCompact("VRAM %.0f%% %.1f/%.0fG", "VRAM %.0f%%", "VRAM %.1f/%.0fG", dispVramUsed,
                              dispVramTotal, g_Config.vramDisplay);
            needSep = true;
        }
    }

    if (!g_otherGpus.empty()) {
        DrawOtherGpusCompact(labGpu, hsTight, [&] {
            if (needSep) {
                ImGui::SameLine(0, hs);
                ImGui::TextColored(OvColV(sepC), "|");
                ImGui::SameLine(0, hs);
            }
            needSep = true;
        });
    }

    if (g_Config.showRAM) {
        if (needSep) {
            ImGui::SameLine(0, hs);
            ImGui::TextColored(OvColV(sepC), "|");
            ImGui::SameLine(0, hs);
        }
        DrawMemoryCompact("RAM %.0f%% %.1f/%.0fG", "RAM %.0f%%", "RAM %.1f/%.0fG", ramUsed, ramTotal,
                          g_Config.ramDisplay);
        needSep = true;
    }

    if (WantBattery()) {
        if (needSep) {
            ImGui::SameLine(0, hs);
            ImGui::TextColored(OvColV(sepC), "|");
            ImGui::SameLine(0, hs);
        }
        ImGui::TextColored(OvColV(ImVec4(.60f, .80f, .90f, 1.f)), "%s", locale::T("BAT"));
        ImGui::SameLine(0, hsTight);
        ImGui::TextColored(OvColV(BatteryCol(g_battery)), "%d%%", g_battery.percent);
        DrawBatteryPlugSuffix(hsTight);
    }

    if (showMetaLine) {
        char timeBuf[32] = {};
        if (showTimeLine)
            FormatOverlayTime(g_Config, timeBuf, sizeof(timeBuf));
        ImGui::SetWindowFontScale(0.78f * ss);
        if (showProcLine)
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.process)), "%s", g_targetProcessName);
        if (showTimeLine) {
            if (showProcLine) ImGui::SameLine(0, 10.f * ss);
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.time)), "%s", timeBuf);
        }
    }

    ImGui::SetWindowFontScale(1.0f);
}

// ═══════════════════════════════════════════════════════════════════════════
// HORIZONTAL COMPACT VIEW
// ═══════════════════════════════════════════════════════════════════════════
static void DrawHorizontalLayout(const OverlayLayoutCtx& c)
{
    const float ovSc     = c.ovSc;
    const bool  ctrlHeld = c.ctrlHeld;
    const float gameFps  = c.gameFps;
    const float cpuUsage = c.cpuUsage;
    const float ramUsed  = c.ramUsed;
    const float ramTotal = c.ramTotal;
    (void)ovSc; (void)ctrlHeld; (void)gameFps; (void)cpuUsage; (void)ramUsed; (void)ramTotal;

    ImGui::SetWindowFontScale(ovSc);
    bool needSep = false;
    
    // FPS
    if (g_Config.showFPS) {
        if (HaveFrames(c)) {
            ImGui::TextColored(OvColV(ColorByFps(gameFps)), "%s", locale::TF("FPS %.0f", gameFps));
        } else {
            ImGui::TextColored(OvCol(.50f,.50f,.55f,1), "%s", locale::T("FPS ---"));
        }
        const ImVec4 lowLabel(.62f, .62f, .68f, 1.f);
        if (g_Config.showFrameTime) {
            ImGui::SameLine(0, 8.f * ovSc);
            if (HaveFrames(c))
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.normal)), "%.1f ms", c.frames->frameTimeMs);
            else
                ImGui::TextColored(OvColV(kNoValueCol), "--- ms");
        }
        if (g_Config.showLows) {
            ImGui::SameLine(0, 8.f * ovSc);
            DrawLowsInline(c, lowLabel, 3.f * ovSc, nullptr);
        }
        if (g_Config.showFrameGraph) {
            ImGui::SameLine(0, 8.f * ovSc);
            DrawFrameTimeGraph("##hz_ft", ImVec2(70.f * ovSc, ImGui::GetTextLineHeight()));
        }
        needSep = true;
    }

    // CPU
    {
        const bool wantCpuHzHz =
            g_Config.showCpuFreq && g_Config.cpuFreqPath[0] && g_lhwmAvailable;
        const bool wantCpuPwrHz =
            g_Config.showCpuPower && !g_lhwmCpuPowerPath.empty() && g_lhwmAvailable;
        const bool wantCpuFanHz =
            g_Config.showCpuFan && !g_lhwmCpuFanPath.empty() && g_lhwmAvailable;
        if (g_Config.showCpuUsage || g_Config.showCpuTemp || wantCpuHzHz || wantCpuPwrHz || wantCpuFanHz) {
            if (needSep) {
                ImGui::SameLine();
                ImGui::TextColored(OvColV(ImVec4(.35f, .35f, .40f, 1)), " | ");
                ImGui::SameLine();
            }
            const bool hasCpuTempVal = g_cpuTempAvailable && g_cpuTemp > 0;
            if (g_Config.showCpuUsage)
                ImGui::TextColored(OvColV(ColorByLoad(cpuUsage)), "%s", locale::TF("CPU %.0f%%", cpuUsage));
            else if (g_Config.showCpuTemp || wantCpuHzHz || wantCpuPwrHz || wantCpuFanHz)
                ImGui::TextColored(OvCol(.78f, .78f, .82f, 1), "%s", locale::T("CPU"));

            if (g_Config.showCpuTemp && hasCpuTempVal) {
                float dispTemp = ToDisplayTemp(g_cpuTemp, g_Config.useFahrenheit);
                ImVec4 tc = ColorByTemp(g_cpuTemp, false);
                if (g_Config.showCpuUsage) ImGui::SameLine(0, 2);
                else ImGui::SameLine(0, 4);
                ImGui::TextColored(OvColV(tc), "%.0f\xC2\xB0%s", dispTemp,
                                   g_Config.useFahrenheit ? "F" : "C");
            } else if (g_Config.showCpuTemp && !g_Config.showCpuUsage) {
                ImGui::SameLine(0, 2);
                ImGui::TextColored(OvCol(.50f, .50f, .55f, 1), "%s", locale::T("---"));
            }

            if (wantCpuHzHz) {
                ImGui::SameLine();
                ImGui::TextColored(OvColV(ImVec4(.35f, .35f, .40f, 1)), " | ");
                ImGui::SameLine();
                InlineFreqSparkMHz("##hz_cpu", g_cpuSpark, g_cpuSparkN, g_cpuClockMHz,
                                   ImVec2(52.f * ovSc, 12.f * ovSc), 6.f * ovSc,
                                   ImVec4(.62f, .62f, .68f, 1.f));
            }
            if (wantCpuPwrHz && g_cpuPower > 0.f) {
                ImGui::SameLine(0, 2);
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.power)), " %s", locale::TF("%.0fW", g_cpuPower));
            }
            if (wantCpuFanHz) {
                ImGui::SameLine(0, 2);
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.fan)), " %s", locale::TF("%.0frpm", g_cpuFanRpm));
            }
            needSep = true;
        }
    }

    // GPU stats via LHWM
    {
        const bool wantGpuHzHz =
            g_Config.showGpuCoreFreq && GpuClockAvailable();
        const bool wantGpuPwrHz =
            g_Config.showGpuPower && GpuPowerAvailable();
        const bool wantGpuFanHz =
            g_Config.showGpuFan && GpuFanAvailable();
        if (g_Config.showGpuUsage || g_Config.showGpuTemp || wantGpuHzHz || wantGpuPwrHz || wantGpuFanHz) {
            if (needSep) {
                ImGui::SameLine();
                ImGui::TextColored(OvColV(ImVec4(.35f, .35f, .40f, 1)), " | ");
                ImGui::SameLine();
            }

            float dispGpuLoad = g_gpuUsage;
            float dispGpuTemp = g_gpuTemp;
            bool hasGpuData = GpuStatsAvailable();

            if (hasGpuData) {
                if (g_Config.showGpuUsage)
                    ImGui::TextColored(OvColV(ColorByLoad(dispGpuLoad)), "%s", locale::TF("GPU %.0f%%", dispGpuLoad));
                else if (g_Config.showGpuTemp || wantGpuHzHz || wantGpuPwrHz || wantGpuFanHz)
                    ImGui::TextColored(OvColV(ImVec4(.78f, .78f, .82f, 1)), "GPU");

                if (g_Config.showGpuTemp && dispGpuTemp > 0) {
                    float dispTemp = ToDisplayTemp(dispGpuTemp, g_Config.useFahrenheit);
                    ImVec4 tc = ColorByTemp(dispGpuTemp, true);
                    if (g_Config.showGpuUsage) ImGui::SameLine(0, 2);
                    else ImGui::SameLine(0, 4);
                    ImGui::TextColored(OvColV(tc), "%.0f\xC2\xB0%s", dispTemp,
                                       g_Config.useFahrenheit ? "F" : "C");
                } else if (g_Config.showGpuTemp && !g_Config.showGpuUsage) {
                    ImGui::SameLine(0, 2);
                    ImGui::TextColored(OvCol(.50f, .50f, .55f, 1), "%s", locale::T("---"));
                }

                if (wantGpuHzHz) {
                    ImGui::SameLine();
                    ImGui::TextColored(OvColV(ImVec4(.35f, .35f, .40f, 1)), " | ");
                    ImGui::SameLine();
                    InlineFreqSparkMHz("##hz_gpu", g_gpuSpark, g_gpuSparkN, g_gpuCoreClockMHz,
                                       ImVec2(52.f * ovSc, 12.f * ovSc), 6.f * ovSc,
                                       ImVec4(.62f, .62f, .68f, 1.f));
                }
                if (wantGpuPwrHz && g_gpuPower > 0.f) {
                    ImGui::SameLine(0, 2);
                    ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.power)), " %s", locale::TF("%.0fW", g_gpuPower));
                }
                if (wantGpuFanHz) {
                    ImGui::SameLine(0, 2);
                    ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.fan)), " %s", locale::TF("%.0frpm", g_gpuFanRpm));
                }
            } else {
                ImGui::TextColored(OvColV(ImVec4(.50f, .50f, .55f, 1)), "GPU N/A");
            }
            needSep = true;
        }
    }

    // VRAM
    if (g_Config.showVRAM) {
        float dispVramUsed = g_vramUsed;
        float dispVramTotal = g_vramTotal;
        if (dispVramTotal > 0) {
            if (needSep) { ImGui::SameLine(); ImGui::TextColored(OvColV(ImVec4(.35f,.35f,.40f,1)), " | "); ImGui::SameLine(); }
            DrawMemoryCompact("VRAM %.0f%% %.1f/%.0fG", "VRAM %.0f%%", "VRAM %.1f/%.0fG", dispVramUsed,
                              dispVramTotal, g_Config.vramDisplay);
            needSep = true;
        }
    }
    
    // Other GPUs
    DrawOtherGpusCompact(ImVec4(.78f, .78f, .82f, 1), 4.f * ovSc, [&] {
        if (needSep) { ImGui::SameLine(); ImGui::TextColored(OvColV(ImVec4(.35f,.35f,.40f,1)), " | "); ImGui::SameLine(); }
        needSep = true;
    });

    // RAM
    if (g_Config.showRAM) {
        if (needSep) { ImGui::SameLine(); ImGui::TextColored(OvColV(ImVec4(.35f,.35f,.40f,1)), " | "); ImGui::SameLine(); }
        DrawMemoryCompact("RAM %.0f%% %.1f/%.0fG", "RAM %.0f%%", "RAM %.1f/%.0fG", ramUsed, ramTotal,
                          g_Config.ramDisplay);
        needSep = true;
    }

    // Battery
    if (WantBattery()) {
        if (needSep) { ImGui::SameLine(); ImGui::TextColored(OvColV(ImVec4(.35f,.35f,.40f,1)), " | "); ImGui::SameLine(); }
        ImGui::TextColored(OvColV(BatteryCol(g_battery)), "%s", locale::TF("BAT %d%%", g_battery.percent));
        DrawBatteryPlugSuffix(4.f * ovSc);
    }
    
    // Process name / time on second line (compact)
    if ((g_Config.showFPS && g_Config.showProcessName && g_targetProcessName[0]) || g_Config.showTime) {
        char timeBuf[32] = {};
        if (g_Config.showTime)
            FormatOverlayTime(g_Config, timeBuf, sizeof(timeBuf));
        ImGui::SetWindowFontScale(0.78f * ovSc);
        if (g_Config.showFPS && g_Config.showProcessName && g_targetProcessName[0])
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.process)), "%s", g_targetProcessName);
        if (g_Config.showTime) {
            if (g_Config.showFPS && g_Config.showProcessName && g_targetProcessName[0])
                ImGui::SameLine(0, 10.f * ovSc);
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.time)), "%s", timeBuf);
        }
        ImGui::SetWindowFontScale(ovSc);
    }
    ImGui::SetWindowFontScale(1.0f);
}

// ═══════════════════════════════════════════════════════════════════════════
// VERTICAL VIEW (default)
// ═══════════════════════════════════════════════════════════════════════════
static void DrawVerticalLayout(const OverlayLayoutCtx& c)
{
    const float ovSc     = c.ovSc;
    const bool  ctrlHeld = c.ctrlHeld;
    const float gameFps  = c.gameFps;
    const float cpuUsage = c.cpuUsage;
    const float ramUsed  = c.ramUsed;
    const float ramTotal = c.ramTotal;
    (void)ovSc; (void)ctrlHeld; (void)gameFps; (void)cpuUsage; (void)ramUsed; (void)ramTotal;

    ImGui::SetWindowFontScale(ovSc);
    bool needSep = false;

    // FPS
    if (g_Config.showFPS) {
        if (HaveFrames(c)) {
            ImGui::TextColored(OvColV(ColorByFps(gameFps)), "%s", locale::TF("FPS  %.0f", gameFps));
        } else {
            ImGui::TextColored(OvCol(.50f,.50f,.55f,1), "%s", locale::T("FPS  ---"));
        }
        if (g_Config.showFrameTime) {
            if (HaveFrames(c))
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.normal)), "FT   %.1f ms", c.frames->frameTimeMs);
            else
                ImGui::TextColored(OvColV(kNoValueCol), "FT   ---");
        }
        if (g_Config.showLows)
            DrawLowsInline(c, ImVec4(.82f, .82f, .88f, 1.f), 6.f * ovSc, " ");
        if (g_Config.showFrameGraph) {
            ImGui::Dummy(ImVec2(0, 1.f * ovSc));
            DrawFrameTimeGraph("##v_ft", ImVec2(150.f * ovSc, 26.f * ovSc));
        }
        // Show tracked process name
        if (g_Config.showProcessName) {
            if (g_targetProcessName[0]) {
                ImGui::SetWindowFontScale(0.82f * ovSc);
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.process)), "  %s", g_targetProcessName);
                ImGui::SetWindowFontScale(ovSc);
            } else {
                ImGui::SetWindowFontScale(0.82f * ovSc);
                ImGui::TextColored(OvCol(.50f,.50f,.55f,1), "%s", locale::T("  (no process)"));
                ImGui::SetWindowFontScale(ovSc);
            }
        }
        if (g_Config.showTime) {
            char timeBuf[32];
            FormatOverlayTime(g_Config, timeBuf, sizeof(timeBuf));
            ImGui::SetWindowFontScale(0.82f * ovSc);
            ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.time)), "  %s", timeBuf);
            ImGui::SetWindowFontScale(ovSc);
        }
        needSep = true;
    } else if (g_Config.showTime) {
        char timeBuf[32];
        FormatOverlayTime(g_Config, timeBuf, sizeof(timeBuf));
        ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.time)), "%s", locale::TF("TIME  %s", timeBuf));
        needSep = true;
    }

    // CPU
    {
        const bool wantCpuHzV =
            g_Config.showCpuFreq && g_Config.cpuFreqPath[0] && g_lhwmAvailable;
        const bool wantCpuPwrV =
            g_Config.showCpuPower && !g_lhwmCpuPowerPath.empty() && g_lhwmAvailable;
        const bool wantCpuFanV =
            g_Config.showCpuFan && !g_lhwmCpuFanPath.empty() && g_lhwmAvailable;
        if (g_Config.showCpuUsage || g_Config.showCpuTemp || wantCpuHzV || wantCpuPwrV || wantCpuFanV) {
            if (needSep) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }
            const bool hasCpuTempVal = g_cpuTempAvailable && g_cpuTemp > 0;
            if (g_Config.showCpuUsage)
                ImGui::TextColored(OvColV(ColorByLoad(cpuUsage)), "%s", locale::TF("CPU  %.0f%%", cpuUsage));
            if (g_Config.showCpuTemp && hasCpuTempVal) {
                float dispTemp = ToDisplayTemp(g_cpuTemp, g_Config.useFahrenheit);
                ImVec4 tc = ColorByTemp(g_cpuTemp, false);
                if (g_Config.showCpuUsage) ImGui::SameLine();
                else ImGui::TextColored(OvCol(.82f, .82f, .88f, 1), "%s", locale::T("CPU  "));
                if (!g_Config.showCpuUsage) ImGui::SameLine(0, 0);
                ImGui::TextColored(OvColV(tc), "%.0f\xC2\xB0%s", dispTemp,
                                   g_Config.useFahrenheit ? "F" : "C");
            } else if (g_Config.showCpuTemp && !g_Config.showCpuUsage) {
                ImGui::TextColored(OvColV(ImVec4(.50f, .50f, .55f, 1)), "CPU  ---");
            }

            if (wantCpuPwrV && g_cpuPower > 0.f)
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.power)), "%s", locale::TF("PWR  %.0f W", g_cpuPower));
            if (wantCpuFanV)
                ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.fan)), "%s", locale::TF("FAN  %.0f RPM", g_cpuFanRpm));
            ImGui::SetWindowFontScale(0.82f * ovSc);
            ImGui::TextColored(OvColV(ImVec4(.42f, .42f, .48f, 1)), "  %s", g_cpuName);
            ImGui::SetWindowFontScale(ovSc);
            if (wantCpuHzV) {
                ImGui::Dummy(ImVec2(0, 3.f * ovSc));
                ImGui::TextColored(OvCol(.48f, .58f, .65f, 1), "%s", locale::T("CPU MHz"));
                ImGui::SameLine();
                DrawMiniSpark("##vsp_cpu", g_cpuSpark, g_cpuSparkN, g_cpuClockMHz,
                              ImVec2(130.f * ovSc, 24.f * ovSc));
            }
            needSep = true;
        }
    }

    // GPU stats via LHWM
    {
        const bool wantGpuHzV =
            g_Config.showGpuCoreFreq && GpuClockAvailable();
        const bool wantGpuPwrV =
            g_Config.showGpuPower && GpuPowerAvailable();
        const bool wantGpuFanV =
            g_Config.showGpuFan && GpuFanAvailable();
        const bool gpuVertBlock = g_Config.showGpuUsage || g_Config.showGpuTemp || wantGpuHzV ||
                                  (g_Config.showVRAM && GpuStatsAvailable()) ||
                                  wantGpuPwrV || wantGpuFanV;
        if (gpuVertBlock) {
            if (needSep) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            float dispGpuLoad = g_gpuUsage;
            float dispGpuTemp = g_gpuTemp;
            float dispVramUsed = g_vramUsed;
            float dispVramTotal = g_vramTotal;
            bool hasGpuData = GpuStatsAvailable();

            if (hasGpuData) {
                if (g_Config.showGpuUsage)
                    ImGui::TextColored(OvColV(ColorByLoad(dispGpuLoad)), "%s", locale::TF("GPU  %.0f%%", dispGpuLoad));
                if (g_Config.showGpuTemp && dispGpuTemp > 0) {
                    float dispTemp = ToDisplayTemp(dispGpuTemp, g_Config.useFahrenheit);
                    ImVec4 tc = ColorByTemp(dispGpuTemp, true);
                    if (g_Config.showGpuUsage) ImGui::SameLine();
                    else ImGui::TextColored(OvCol(.82f, .82f, .88f, 1), "%s", locale::T("GPU  "));
                    if (!g_Config.showGpuUsage) ImGui::SameLine(0, 0);
                    ImGui::TextColored(OvColV(tc), "%.0f\xC2\xB0%s", dispTemp,
                                       g_Config.useFahrenheit ? "F" : "C");
                } else if (g_Config.showGpuTemp && !g_Config.showGpuUsage) {
                    ImGui::TextColored(OvCol(.50f, .50f, .55f, 1), "%s", locale::T("GPU  ---"));
                }
                // VRAM usage
                if (g_Config.showVRAM && dispVramTotal > 0) {
                    DrawMemoryVertical("VRAM %.0f%%", "VRAM", dispVramUsed, dispVramTotal,
                                       g_Config.vramDisplay, " %.1f / %.0f GB");
                }
                if (wantGpuPwrV && g_gpuPower > 0.f)
                    ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.power)), "%s", locale::TF("PWR  %.0f W", g_gpuPower));
                if (wantGpuFanV)
                    ImGui::TextColored(OvColV(ThemeCol(g_Config.theme.fan)), "%s", locale::TF("FAN  %.0f RPM", g_gpuFanRpm));
            } else {
                ImGui::TextColored(OvCol(.50f, .50f, .55f, 1), "%s", locale::T("GPU  N/A"));
            }
            ImGui::SetWindowFontScale(0.82f * ovSc);
            ImGui::TextColored(OvColV(ImVec4(.42f, .42f, .48f, 1)), "  %s", g_gpuName);
            ImGui::SetWindowFontScale(ovSc);
            if (wantGpuHzV && hasGpuData) {
                ImGui::Dummy(ImVec2(0, 3.f * ovSc));
                ImGui::TextColored(OvCol(.48f, .58f, .65f, 1), "%s", locale::T("GPU MHz"));
                ImGui::SameLine();
                DrawMiniSpark("##vsp_gpu", g_gpuSpark, g_gpuSparkN, g_gpuCoreClockMHz,
                              ImVec2(130.f * ovSc, 24.f * ovSc));
            }
            needSep = true;
        }
    }

    // Other GPUs: one block each, like the selected GPU's (usage, temperature, VRAM, name)
    {
        int n = 2;
        for (const OtherGpuStats& g : g_otherGpus) {
            if (needSep) { ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing(); }
            needSep = true;
            if (g.usage >= 0.f)
                ImGui::TextColored(OvColV(ColorByLoad(g.usage)), "GPU%d %.0f%%", n, g.usage);
            else
                ImGui::TextColored(OvCol(.82f, .82f, .88f, 1), "GPU%d", n);
            ImGui::SameLine();
            if (g.tempC > 0.f) DrawOtherGpuTempValue(g);
            else if (g.usage < 0.f) ImGui::TextColored(OvColV(kNoValueCol), "---");
            else ImGui::NewLine();
            if (g_Config.showVRAM && g.vramTotalGB > 0.f && g.vramUsedGB >= 0.f)
                DrawMemoryVertical("VRAM %.0f%%", "VRAM", g.vramUsedGB, g.vramTotalGB, g_Config.vramDisplay,
                                   " %.1f / %.0f GB");
            ImGui::SetWindowFontScale(0.82f * ovSc);
            ImGui::TextColored(OvColV(ImVec4(.42f, .42f, .48f, 1)), "  %s", g.name);
            ImGui::SetWindowFontScale(ovSc);
            n++;
        }
    }

    // RAM
    if (g_Config.showRAM) {
        if (needSep) { ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing(); }
        DrawMemoryVertical("RAM  %.0f%%", "RAM ", ramUsed, ramTotal, g_Config.ramDisplay, " %.1f / %.1f GB");
        needSep = true;
    }

    // Battery
    if (WantBattery()) {
        if (needSep) { ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing(); }
        ImGui::TextColored(OvColV(BatteryCol(g_battery)), "%s", locale::TF("BAT  %d%%", g_battery.percent));
        DrawBatteryPlugSuffix(6.f * ovSc);
    }
    ImGui::SetWindowFontScale(1.0f);
}

// The overlay window sits exactly around the stats box. Its size is rounded up so that values
// changing width ("9%" -> "10%") rarely resize it; the extra strip is fully transparent.
static void PlaceOverlayWindow(int x, int y, int w, int h)
{
    static HWND lastHwnd = nullptr;
    static RECT last = {};
    w = (w + 31) / 32 * 32;
    h = (h + 31) / 32 * 32;
    const RECT r = { x, y, x + w, y + h };
    if (lastHwnd == g_hwnd && EqualRect(&r, &last)) return;
    lastHwnd = g_hwnd;
    last = r;
    SetWindowPos(g_hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

static float ClampF(float v, float lo, float hi) { return v > hi ? (hi > lo ? hi : lo) : (v < lo ? lo : v); }

void RunOverlayFrame()
{
    constexpr double kFrameMs = 100.0;             // stats: the FPS capture updates 10 times a second
    constexpr double kInteractMs = 1000.0 / 60.0;  // while CTRL is held over the overlay
    constexpr double kPollMs = 30.0;               // hotkeys and CTRL between frames
    static double lastFrame = 0.0;
    static int  layoutPasses = 0;  // frames drawn off screen while the box settles on its size

    // ── Hotkeys (user-configurable) ──
    if (GetAsyncKeyState(g_Config.toggleKey) & 1)
        g_OvlVisible = !g_OvlVisible;
    if (GetAsyncKeyState(g_Config.exitKey) & 1)
        { g_Running = false; return; }
    if (g_Config.resetStatsKey != 0 && (GetAsyncKeyState(g_Config.resetStatsKey) & 1))
        fps::Reset();  // restart the 1% / 0.1% lows (e.g. after a loading screen)

    // ── Show/Hide window based on visibility flag ──
    static bool wasVisible = true;
    if (g_OvlVisible != wasVisible) {
        ShowWindow(g_hwnd, g_OvlVisible ? SW_SHOWNA : SW_HIDE);
        if (g_OvlVisible) { BringOverlayToTop(); ForceNextPresent(); lastFrame = 0.0; }
        wasVisible = g_OvlVisible;
    }

    if (!g_OvlVisible) {
        // Hidden: keep the tray icons live (stats are only read while something shows them).
        if (g_Config.trayIcons && NowMs() - lastFrame >= kFrameMs) {
            lastFrame = NowMs();
            UpdateLiveStats();
            UpdateTrayStats();
        }
        WaitForWork(50.0);
        return;
    }

    // ── Stay above the game ──
    // Re-assert topmost whenever another window comes to the foreground (a game being started
    // or switched back to) and every 2 s as a fallback (games that re-raise themselves).
    {
        static HWND lastForeground = nullptr;
        static ULONGLONG lastRaise = 0;
        static bool wasShown = false;
        const HWND fg = GetForegroundWindow();
        const ULONGLONG nowMs = GetTickCount64();
        if (!wasShown || fg != lastForeground || nowMs - lastRaise >= 2000) {
            if (fg != g_hwnd) BringOverlayToTop();
            ForceNextPresent();
            lastForeground = fg;
            lastRaise = nowMs;
        }
        wasShown = true;
    }

    // ── Handle CTRL key for dragging / right-click menu ──
    // Only respond to CTRL when cursor is hovering over the overlay
    POINT cursorPt; GetCursorPos(&cursorPt);
    bool cursorOverOverlay = PtInRect(&g_overlayBounds, cursorPt);
    bool ctrlKeyDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool leftMouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    
    // Track interaction and drag state separately
    // - interactionActive: controls click-through and the CTRL look
    // - g_isDragging: the box follows the mouse
    static bool interactionActive = false;
    static bool leftWasDown = false;
    static POINT grab = {};  // cursor position inside the box when the drag started
    const bool leftJustPressed = leftMouseDown && !leftWasDown;
    leftWasDown = leftMouseDown;

    if (!leftMouseDown) {
        g_isDragging = false;
    }

    // Enter interaction mode: Ctrl held AND cursor over overlay
    if (ctrlKeyDown && cursorOverOverlay) {
        interactionActive = true;
    }
    // Exit interaction mode: Ctrl released, OR (cursor left overlay AND not actively interacting)
    else if (!ctrlKeyDown) {
        interactionActive = false;
        g_isDragging = false;
    }
    else if (!cursorOverOverlay && !leftMouseDown) {
        // Only exit if cursor left AND not holding mouse button
        interactionActive = false;
    }
    // While mouse is held, stay in interaction mode regardless of cursor position
    
    bool ctrlHeld = interactionActive;
    
    // Manage click-through state
    // IMPORTANT: Don't re-enable click-through while mouse button is held
    // (this would interrupt an ongoing drag operation)
    static bool wasCtrlHeld = false;
    if (ctrlHeld && !wasCtrlHeld) {
        // Entering interaction mode - disable click-through
        SetClickThrough(false);
        wasCtrlHeld = true;
    } else if (!ctrlHeld && wasCtrlHeld && !leftMouseDown) {
        // Exiting interaction mode - re-enable click-through only if mouse is released
        SetClickThrough(true);
        wasCtrlHeld = false;
    }
    
    // Right-click context menu (when CTRL is held AND right-click happens IN interaction mode)
    // Track right mouse button state to detect fresh clicks (not clicks from elsewhere)
    static bool rightMouseWasDown = false;
    bool rightMouseDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    bool rightMouseJustPressed = rightMouseDown && !rightMouseWasDown;
    rightMouseWasDown = rightMouseDown;
    
    // Only show menu if right-click happened while already in interaction mode
    if (ctrlHeld && rightMouseJustPressed) {
        HMENU m = CreatePopupMenu();
        AppendMenuUtf8(m, MF_STRING, IDM_HIDE, locale::T("Hide Overlay"));
        AppendMenuUtf8(m, MF_STRING, IDM_RESET_POS, locale::T("Reset Position"));
        AppendMenu(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuUtf8(m, MF_STRING, IDM_SETTINGS, locale::T("Settings"));
        AppendMenuUtf8(m, MF_STRING, IDM_EXIT, locale::T("Exit"));
        SetForegroundWindow(g_hwnd);
        int cmd = TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                 cursorPt.x, cursorPt.y, 0, g_hwnd, nullptr);
        DestroyMenu(m);
        switch (cmd) {
            case IDM_HIDE:       g_OvlVisible = false;           break;
            case IDM_RESET_POS:
                g_Config.customX = -1.f;
                g_Config.customY = -1.f;
                g_overlayForceCornerSnap = true;
                SaveConfig(g_Config);
                break;
            case IDM_SETTINGS: g_Pending = CMD_SHOW_SETTINGS;  break;
            case IDM_EXIT:     g_Pending = CMD_EXIT;           break;
        }
    }

    if (!g_OvlVisible) return;

    // ── Dragging: remember where the box goes, relative to the work area ──
    RECT work{};
    SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
    const float wx = (float)work.left;
    const float wy = (float)work.top;
    const float sw = (float)(work.right - work.left);
    const float sh = (float)(work.bottom - work.top);
    if (ctrlHeld && leftJustPressed && cursorOverOverlay) {
        g_isDragging = true;
        grab = { cursorPt.x - g_overlayBounds.left, cursorPt.y - g_overlayBounds.top };
    }
    if (g_isDragging) {
        const float boxW = (float)(g_overlayBounds.right - g_overlayBounds.left);
        const float boxH = (float)(g_overlayBounds.bottom - g_overlayBounds.top);
        g_Config.customX = ClampF((float)(cursorPt.x - grab.x) - wx, 0.f, sw - boxW);
        g_Config.customY = ClampF((float)(cursorPt.y - grab.y) - wy, 0.f, sh - boxH);
    }

    // ── Pacing: input is polled above; a frame is only built when it is due ──
    {
        static bool interactedLastFrame = false;
        const double now = NowMs();
        const bool stateChanged = ctrlHeld != interactedLastFrame || g_overlayForceCornerSnap;
        const double wait = lastFrame + (ctrlHeld ? kInteractMs : kFrameMs) - now;
        if (wait > 0.0 && !stateChanged && layoutPasses == 0) {
            WaitForWork(wait < kPollMs ? wait : kPollMs);
            return;
        }
        interactedLastFrame = ctrlHeld;
        g_overlayForceCornerSnap = false;  // the position below is always taken from g_Config
        lastFrame = now;
    }

    // ── Tracked process, CPU / GPU / RAM readings ──
    UpdateLiveStats();
    UpdateTrayStats();
    const float cpuUsage = g_cpuUsage;
    const float ramUsed  = g_ramUsed;
    const float ramTotal = g_ramTotal;

    // ── Game frame statistics (PresentMon capture, refreshed in UpdateLiveStats) ──
    const fps::FrameStats frames = g_frameStats;
    const float gameFps = frames.fps;

    // ── ImGui frame ──
    // The stats box is drawn at the window's origin and the window itself is moved on screen.
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::GetIO().DisplaySize = ImVec2(sw, sh);  // the box may grow up to the work area
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.f, 0.f), ImGuiCond_Always);

    ImGui::SetNextWindowBgAlpha(OverlayBgAlpha(ctrlHeld));

    const float ovSc = g_Config.overlayScale / 100.f;

    const ImGuiWindowFlags wf =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;

    if (g_Config.layoutStyle == LAYOUT_STEAM) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f * ovSc, 6.f * ovSc));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.f * ovSc, 2.f * ovSc));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        const float steamBgA = g_Config.transparentBackground && !ctrlHeld ? 0.f : 1.f;
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, steamBgA));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.22f, 0.24f, 0.f));
    }

    if (g_overlayFont) ImGui::PushFont(g_overlayFont, 0.0f);  // font from the Colors page
    ImGui::Begin("##ovl", nullptr, wf);
    
    ImGuiWindow* const box = ImGui::GetCurrentWindow();
    const ImVec2 boxSize = ImGui::GetWindowSize();

    // ── Draw glowing border when CTRL is held ──
    if (ctrlHeld) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wMin = ImGui::GetWindowPos();
        ImVec2 wMax = ImVec2(wMin.x + ImGui::GetWindowSize().x, wMin.y + ImGui::GetWindowSize().y);
        
        // Animated glow effect (pulsing)
        float t = (float)fmod(ImGui::GetTime() * 2.0, 3.14159 * 2.0);
        float glow = 0.6f + 0.4f * sinf(t);
        
        // Draw multiple borders for glow effect (outer to inner)
        ImU32 glowColor1 = IM_COL32(80, 180, 255, (int)(40 * glow));
        ImU32 glowColor2 = IM_COL32(80, 180, 255, (int)(80 * glow));
        ImU32 glowColor3 = IM_COL32(100, 200, 255, (int)(160 * glow));
        ImU32 coreColor  = IM_COL32(120, 220, 255, (int)(255 * glow));
        
        dl->AddRect(ImVec2(wMin.x - 4, wMin.y - 4), ImVec2(wMax.x + 4, wMax.y + 4), glowColor1, 8.0f, 0, 3.0f);
        dl->AddRect(ImVec2(wMin.x - 2, wMin.y - 2), ImVec2(wMax.x + 2, wMax.y + 2), glowColor2, 6.0f, 0, 2.0f);
        dl->AddRect(ImVec2(wMin.x - 1, wMin.y - 1), ImVec2(wMax.x + 1, wMax.y + 1), glowColor3, 4.0f, 0, 1.5f);
        dl->AddRect(wMin, wMax, coreColor, 4.0f, 0, 1.0f);
    }

    BeginTextEffect();  // shadow / outline is added under everything drawn until EndTextEffect
    const OverlayLayoutCtx ctx = { ovSc, ctrlHeld, gameFps, cpuUsage, ramUsed, ramTotal, &frames };
    if (g_Config.layoutStyle == LAYOUT_STEAM)
        DrawSteamLayout(ctx);
    else if (g_Config.layoutStyle == LAYOUT_HORIZONTAL)
        DrawHorizontalLayout(ctx);
    else
        DrawVerticalLayout(ctx);

    // ── Show helper text when CTRL is held ──
    if (ctrlHeld) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        float helpSc = 0.85f * ovSc;
        ImGui::SetWindowFontScale(helpSc);
        ImGui::TextColored(OvCol(0.5f, 0.75f, 1.0f, 1.0f), "%s", locale::T("Drag to move | Right-click for menu"));
        ImGui::SetWindowFontScale(1.0f);
    }

    EndTextEffect(g_Config.textEffect, ovSc);
    ImGui::End();
    if (g_overlayFont) ImGui::PopFont();

    if (g_Config.layoutStyle == LAYOUT_STEAM) {
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(4);
    }

    // ImGui sizes the box from the previous frame's text. Redo the frame right away when the text
    // no longer fits, so a cut-off box is never shown.
    const ImVec2 nextSize = ImGui::CalcWindowNextAutoFitSize(box);
    if ((box->Hidden || nextSize.x != boxSize.x || nextSize.y != boxSize.y) && layoutPasses < 4) {
        layoutPasses++;
        ImGui::EndFrame();
        return;
    }
    layoutPasses = 0;

    // ── Where the box goes: dragged position (relative to the work area) or corner preset ──
    const float margin = (g_Config.layoutStyle == LAYOUT_STEAM) ? 0.f : 16.f;
    float x = margin, y = margin;
    if (g_Config.customX >= 0 && g_Config.customY >= 0) {
        x = ClampF(g_Config.customX, 0.f, sw - boxSize.x);
        y = ClampF(g_Config.customY, 0.f, sh - boxSize.y);
    } else {
        const int p = g_Config.position;
        if (p == POS_TOP_CENTER || p == POS_BOTTOM_CENTER)     x = (sw - boxSize.x) * 0.5f;
        else if (p == POS_TOP_RIGHT || p == POS_BOTTOM_RIGHT)  x = sw - margin - boxSize.x;
        if (p == POS_BOTTOM_LEFT || p == POS_BOTTOM_CENTER || p == POS_BOTTOM_RIGHT)
            y = sh - margin - boxSize.y;
    }
    const int px = (int)(wx + x), py = (int)(wy + y);
    g_overlayBounds = { px, py, px + (int)ceilf(boxSize.x), py + (int)ceilf(boxSize.y) };
    PlaceOverlayWindow(px, py, (int)ceilf(boxSize.x), (int)ceilf(boxSize.y));

    Present(0, 0, 0, 0);
}
