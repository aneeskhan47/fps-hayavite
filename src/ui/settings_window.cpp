#include "ui/settings_window.h"

#include "app/app.h"
#include "app/startup_task.h"
#include "app/update_checker.h"
#include "app/window.h"
#include "config/config.h"
#include "fps/fps_tracker.h"
#include "locale/locale.h"
#include "stats/live_stats.h"
#include "stats/sensors.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <shellapi.h>
#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

// Redraw pacing: smooth while the window is being used, a few checks a second otherwise (sensor
// loading state, update notice), nothing while minimized.
static bool WaitForNextSettingsFrame()
{
    constexpr double kActiveMs = 1000.0 / 60.0;
    constexpr double kIdleMs = 250.0;
    constexpr double kActiveForMs = 600.0;  // after the last input: hover delays, queued events
    static double lastFrame = 0.0;

    // The settings hotkey is polled between frames.
    const double pollMs = g_Config.settingsKey != 0 ? 50.0 : kIdleMs;

    if (IsIconic(g_hwnd)) { WaitForWork(pollMs); return false; }
    const double now = NowMs();
    const bool active = g_listeningFor != 0 || now - g_lastInputMs < kActiveForMs;
    const double wait = lastFrame + (active ? kActiveMs : kIdleMs) - now;
    if (wait > 0.0) { WaitForWork(wait < pollMs ? wait : pollMs); return false; }
    lastFrame = now;
    return true;
}

void RunSettingsFrame()
{
    if (!WaitForNextSettingsFrame()) return;
    ImGuiIO& io = ImGui::GetIO();

    // ── Hotkey listener (runs even during config rendering) ──
    if (g_listeningFor != 0) {
        // Check if ESC was pressed to cancel
        if (GetAsyncKeyState(VK_ESCAPE) & 1) {
            g_listeningFor = 0;
        } else {
            for (int vk = 1; vk < 256; vk++) {
                // Skip mouse buttons and modifier-only keys we don't want
                if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) continue;
                if (vk == VK_ESCAPE) continue;  // handled above
                if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) continue;
                if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) continue;
                if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) continue;  // Alt keys
                
                if (GetAsyncKeyState(vk) & 1) {
                    if (g_listeningFor == 1) g_Config.toggleKey = vk;
                    if (g_listeningFor == 2) g_Config.exitKey   = vk;
                    if (g_listeningFor == 3) g_Config.resetStatsKey = vk;
                    if (g_listeningFor == 4) g_Config.settingsKey = vk;
                    g_listeningFor = 0;
                    break;
                }
            }
        }
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##cfg", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings |
        // The page child scrolls on its own; the outer window must never need a scrollbar.
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);


    // ── Title ──
    const float headerY = ImGui::GetCursorPosY();
    const bool rtl = locale::IsRtl();
    const float headerButtonsW = CalcHeaderLinkButtonsWidth();
    const float headerButtonsH = CalcHeaderLinkButtonsHeight();
    float titleRowBottom = headerY;
    if (rtl) {
        DrawHeaderExternalLinkButtonsAt(ImGui::GetWindowContentRegionMin().x, headerY);
        ImGui::SetWindowFontScale(1.4f);
        const char* title = locale::T("FPS Hayavite");
        const float titleW = ImGui::CalcTextSize(title).x;
        ImGui::SetWindowFontScale(1.0f);
        const float verW = ImGui::CalcTextSize(APP_VERSION).x + ImGui::CalcTextSize(" ").x;
        ImGui::SetCursorPos(ImVec2(ImGui::GetWindowContentRegionMax().x - titleW - verW, headerY));
        ImGui::SetWindowFontScale(1.4f);
        ImGui::TextColored(ImVec4(.35f,.78f,1,1), "%s", title);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine(0, 0);
        ImGui::TextColored(ImVec4(.45f,.45f,.5f,1), " %s", APP_VERSION);
        titleRowBottom = ImGui::GetCursorPosY();
    } else {
        ImGui::SetWindowFontScale(1.4f);
        ImGui::TextColored(ImVec4(.35f,.78f,1,1), "%s", locale::T("FPS Hayavite"));
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine(); ImGui::TextColored(ImVec4(.45f,.45f,.5f,1), " %s", APP_VERSION);
        titleRowBottom = ImGui::GetCursorPosY();
        const float headerButtonsX = ImGui::GetWindowContentRegionMax().x - headerButtonsW;
        DrawHeaderExternalLinkButtonsAt(headerButtonsX, headerY);
    }

    const float headerButtonsBottom = headerY + headerButtonsH;
    float headerNextY = (titleRowBottom > headerButtonsBottom ? titleRowBottom : headerButtonsBottom) + 4.f;

    if (g_updateAvailable) {
        ImGui::SetCursorPosY(headerNextY);
        if (rtl) {
            const char* upd = locale::T("Update available!");
            float bw = ImGui::CalcTextSize(upd).x + ImGui::GetStyle().FramePadding.x * 2.f;
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.2f,.9f,.4f,1));
        if (ImGui::SmallButton(locale::T("Update available!"))) {
            ShellExecuteA(nullptr, "open",
                "https://github.com/aneeskhan47/fps-overlay/releases/latest",
                nullptr, nullptr, SW_SHOWNORMAL);
        }
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            TooltipWrappedFmt("%s", locale::TF("Click to download %s", g_latestVersion));
        headerNextY = ImGui::GetItemRectMax().y + 4.f;
    }

    ImGui::SetCursorPosY(headerNextY);
    DrawDeveloperAttributionLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().ItemSpacing.y);

    ImGui::Separator();

    // Below the sidebar / page row: item spacing, Spacing(), the 42 px Start button and the
    // window's bottom padding. (A fixed 56 px was too small and made the outer window scroll.)
    const ImGuiStyle& style = ImGui::GetStyle();
    const float footerH = style.ItemSpacing.y * 2.f + 42.f + style.WindowPadding.y;
    float bodyH = ImGui::GetContentRegionAvail().y - footerH;
    if (bodyH < 80.f) bodyH = 80.f;
    const float sideW = kSettingsSidebarW;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float pageW = ImGui::GetContentRegionAvail().x - sideW - gap;

    auto drawSidebar = [&]() {
        ImGui::BeginChild("##settings_nav", ImVec2(sideW, bodyH), true);
        const char* tabs[] = {
            "Display", "GPU", "Frequency", "Appearance", "Colors", "Tray Icons", "Temperature",
            "Hotkeys", "Startup", "Language", "About"
        };
        for (int i = 0; i < SETTINGS_TAB_COUNT; ++i) {
            bool sel = (g_Config.settingsTab == i);
            if (ImGui::Selectable(locale::T(tabs[i]), sel))
                g_Config.settingsTab = i;
        }
        ImGui::EndChild();
    };

    auto drawPage = [&](float width) {
        ImGui::BeginChild("##settings_page", ImVec2(width, bodyH), true);

        if (g_Config.settingsTab == SETTINGS_TAB_DISPLAY) {
            RtlSectionTitle(locale::T("DISPLAY"));
            ImGui::Spacing();
            if (!g_isAdmin)
                RtlCheckboxHint(locale::T("  FPS Counter (game)"), &g_Config.showFPS,
                                locale::T("(needs admin!)"), ImVec4(.9f,.4f,.2f,1));
            else
                RtlCheckbox(locale::T("  FPS Counter (game)"), &g_Config.showFPS);
            if (g_Config.showFPS) {
                ImGui::Indent(16.f);
                RtlCheckbox(locale::T("  Frame time (ms)"), &g_Config.showFrameTime);
                if (ImGui::IsItemHovered())
                    TooltipWrapped(locale::T("Average time between frames over the last quarter second."));
                RtlCheckbox(locale::T("  1% / 0.1% low FPS"), &g_Config.showLows);
                if (ImGui::IsItemHovered())
                    TooltipWrapped(locale::T(
                        "FPS of the slowest 1% and 0.1% of frames (99th / 99.9th percentile frame time),\n"
                        "the same definition PresentMon uses. Low values compared to the average FPS mean stutter."));
                if (g_Config.showLows) {
                    ImGui::Indent(16.f);
                    ImGui::SetNextItemWidth(-1);
                    ImGui::SliderInt("##lowswin", &g_Config.lowsWindowSec, 5, 120, locale::TF("Last %d s", g_Config.lowsWindowSec));
                    if (ImGui::IsItemDeactivatedAfterEdit())
                        fps::SetLowsWindowSeconds(g_Config.lowsWindowSec);
                    if (ImGui::IsItemHovered())
                        TooltipWrapped(locale::T("How many seconds of frames the lows are computed over.\n"
                                                 "A reset hotkey can be set on the Hotkeys page."));
                    ImGui::Unindent(16.f);
                }
                RtlCheckbox(locale::T("  Frame time graph"), &g_Config.showFrameGraph);
                if (ImGui::IsItemHovered())
                    TooltipWrapped(locale::T("Frame times of the last few seconds; spikes are stutters."));
                ImGui::Unindent(16.f);
            }            RtlCheckbox(locale::T("  CPU Usage"), &g_Config.showCpuUsage);
            RtlCheckbox(locale::T("  CPU Temp"), &g_Config.showCpuTemp);
            {
                const bool lhwmBusy = !g_lhwmInitFinished.load(std::memory_order_acquire);
                const bool lhwmBad = !g_lhwmAvailable || g_lhwmCpuPowerPath.empty();
                if (lhwmBusy || lhwmBad)
                    RtlCheckboxHint(locale::T("  CPU Power (W)"), &g_Config.showCpuPower,
                                    locale::T(lhwmBusy ? "(loading…)" : "(unavailable)"),
                                    lhwmBusy ? ImVec4(.55f,.55f,.58f,1) : ImVec4(.9f,.4f,.2f,1));
                else
                    RtlCheckbox(locale::T("  CPU Power (W)"), &g_Config.showCpuPower);
            }
            {
                const bool lhwmBusy = !g_lhwmInitFinished.load(std::memory_order_acquire);
                const bool lhwmBad = !g_lhwmAvailable || g_lhwmCpuFanPath.empty();
                if (lhwmBusy || lhwmBad)
                    RtlCheckboxHint(locale::T("  CPU Fan (RPM)"), &g_Config.showCpuFan,
                                    locale::T(lhwmBusy ? "(loading…)" : "(unavailable)"),
                                    lhwmBusy ? ImVec4(.55f,.55f,.58f,1) : ImVec4(.9f,.4f,.2f,1));
                else
                    RtlCheckbox(locale::T("  CPU Fan (RPM)"), &g_Config.showCpuFan);
            }
            RtlCheckbox(locale::T("  GPU Usage"), &g_Config.showGpuUsage);
            {
                // GPU rows: native readings (NVML / D3DKMT / PDH) first, LHWM sensors as fallback
                auto gpuMetricRow = [](const char* label, bool* v, MetricState st) {
                    if (st == METRIC_OK)
                        RtlCheckbox(locale::T(label), v);
                    else
                        RtlCheckboxHint(locale::T(label), v,
                                        locale::T(st == METRIC_LOADING ? "(loading…)" : "(unavailable)"),
                                        st == METRIC_LOADING ? ImVec4(.55f,.55f,.58f,1) : ImVec4(.9f,.4f,.2f,1));
                };
                gpuMetricRow("  GPU Temp", &g_Config.showGpuTemp,
                             GpuMetricState(g_gpuNative.tempC >= 0.f, !g_lhwmGpuTempPath.empty()));
                gpuMetricRow("  GPU Power (W)", &g_Config.showGpuPower,
                             GpuMetricState(g_gpuNative.powerW >= 0.f, !g_lhwmGpuPowerPath.empty()));
                gpuMetricRow("  GPU Fan (RPM)", &g_Config.showGpuFan,
                             GpuMetricState(g_gpuNative.fanRpm >= 0.f, !g_lhwmGpuFanPath.empty()));
                gpuMetricRow("  GPU VRAM Usage", &g_Config.showVRAM,
                             GpuMetricState(g_gpuNative.vramUsedGB >= 0.f, !g_lhwmGpuVramUsedPath.empty()));
            }
            // RAM / VRAM: percent and GB, percent only, or GB only
            auto memoryFormatCombo = [](const char* id, int* mode) {
                const char* items[] = { locale::T("Percent and GB"), locale::T("Percent only"),
                                        locale::T("GB only (used / total)") };
                ImGui::Indent(16.f);
                ImGui::SetNextItemWidth(-1);
                ImGui::Combo(id, mode, items, 3);
                ImGui::Unindent(16.f);
            };
            if (g_Config.showVRAM) memoryFormatCombo("##vramfmt", &g_Config.vramDisplay);
            RtlCheckbox(locale::T("  RAM Usage"), &g_Config.showRAM);
            if (g_Config.showRAM) memoryFormatCombo("##ramfmt", &g_Config.ramDisplay);
            if (g_battery.present)
                RtlCheckbox(locale::T("  Battery"), &g_Config.showBattery);
            else
                RtlCheckboxHint(locale::T("  Battery"), &g_Config.showBattery, locale::T("(no battery)"),
                                ImVec4(.55f,.55f,.58f,1));
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Battery charge and whether the laptop is plugged in."));
            RtlCheckbox(locale::T("  Show process name"), &g_Config.showProcessName);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Tracked game / process label on the overlay (all layouts)."));
            RtlCheckbox(locale::T("  Show Time"), &g_Config.showTime);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Current local time on the overlay (all layouts)."));
            if (g_Config.showTime) {
                ImGui::Indent(16.f);
                const char* timeFormats[] = { locale::T("24 Hour"), locale::T("12 Hour (AM/PM)") };
                ImGui::SetNextItemWidth(-1);
                ImGui::Combo("##timefmt", &g_Config.timeFormat, timeFormats, 2);
                RtlMutedText(locale::T("  Time Format"));
                RtlCheckbox(locale::T("  Show Seconds"), &g_Config.timeShowSeconds);
                ImGui::Unindent(16.f);
            }
            ImGui::Spacing(); ImGui::Spacing();
            RtlSectionTitle(locale::T("REFRESH RATE"));
            ImGui::Spacing();
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderInt("##statsinterval", &g_Config.statsIntervalSec, 1, 10, "%d s", ImGuiSliderFlags_AlwaysClamp);
            RtlMutedText(locale::T("Seconds between stat readings. Higher values use less CPU; FPS stays live."));
            ImGui::Spacing();
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderInt("##lhwminterval", &g_Config.lhwmIntervalSec, 1, 10, "%d s", ImGuiSliderFlags_AlwaysClamp);
            RtlMutedText(locale::T("Seconds between LibreHardwareMonitor readings (CPU temperature, power, fan and clock)."));
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_GPU) {
            RtlSectionTitle(locale::T("GPU SELECTION"));
            ImGui::Spacing();
            if (g_gpuCount > 0) {
                const char* previewName = (g_Config.selectedGpu >= 0 && g_Config.selectedGpu < g_gpuCount)
                    ? g_gpuList[g_Config.selectedGpu].name
                    : locale::T("Select GPU...");
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##gpuselect", previewName)) {
                    for (int i = 0; i < g_gpuCount; i++) {
                        bool isSelected = (g_Config.selectedGpu == i);
                        if (ImGui::Selectable(g_gpuList[i].name, isSelected))
                            SelectGpu(i);
                        if (isSelected) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                if (g_gpuCount > 1) {
                    RtlMutedText(locale::T("Multiple GPUs detected - select which to monitor"));
                    ImGui::Spacing(); ImGui::Spacing();
                    RtlSectionTitle(locale::T("ALSO SHOW"));
                    ImGui::Spacing();
                    for (int i = 0; i < g_gpuCount; i++) {
                        if (i == g_Config.selectedGpu) continue;
                        bool on = NameListContains(g_Config.extraGpus, g_gpuList[i].name);
                        ImGui::PushID(i);
                        if (ImGui::Checkbox(g_gpuList[i].name, &on))
                            NameListSet(g_Config.extraGpus, sizeof(g_Config.extraGpus), g_gpuList[i].name, on);
                        ImGui::PopID();
                    }
                    RtlMutedText(locale::T("Shown as GPU2, GPU3... below the selected GPU: usage, temperature and VRAM."));
                }
            } else {
                ImGui::TextColored(ImVec4(.55f,.55f,.58f,1), "%s",
                    locale::T(!g_lhwmInitFinished.load(std::memory_order_acquire)
                        ? "(loading…)" : "(unavailable)"));
            }
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_FREQUENCY) {
            RtlSectionTitle(locale::T("FREQUENCY"));
            ImGui::Spacing();
            if (!g_lhwmInitFinished.load(std::memory_order_acquire)) {
                ImGui::TextColored(ImVec4(.55f,.55f,.58f,1), "%s", locale::T("Initializing LibreHardwareMonitor…"));
            } else if (!g_lhwmAvailable) {
                ImGui::TextColored(ImVec4(.55f,.55f,.58f,1), "%s", locale::T("Requires LibreHardwareMonitor."));
            } else {
                RtlCheckbox(locale::T("  Show CPU frequency"), &g_Config.showCpuFreq);
                if (g_Config.showCpuFreq) {
                    ImGui::Indent();
                    const char* cpuPrev = locale::T("(select sensor)");
                    for (const auto& o : g_cpuClockOpts) {
                        if (strcmp(g_Config.cpuFreqPath, o.second.c_str()) == 0) {
                            cpuPrev = o.first.c_str();
                            break;
                        }
                    }
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::BeginCombo("##cpuclkcombo", cpuPrev)) {
                        for (const auto& o : g_cpuClockOpts) {
                            bool isSel = (strcmp(g_Config.cpuFreqPath, o.second.c_str()) == 0);
                            if (ImGui::Selectable(o.first.c_str(), isSel))
                                snprintf(g_Config.cpuFreqPath, sizeof(g_Config.cpuFreqPath), "%s", o.second.c_str());
                            if (isSel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }
                    if (g_cpuClockOpts.empty())
                        ImGui::TextColored(ImVec4(.85f,.45f,.35f,1), "%s",
                            locale::T("  No CPU clock sensors found."));
                    ImGui::Unindent();
                }
            }
            // GPU clock: native source (NVML / D3DKMT) needs no LHWM; LHWM sensors are
            // added to the list once it has loaded.
            if (g_gpuCount > 0) {
                RtlCheckbox(locale::T("  Show GPU core frequency"), &g_Config.showGpuCoreFreq);
                if (g_Config.showGpuCoreFreq) {
                    ImGui::Indent();
                    GpuInfo& gg = g_gpuList[g_Config.selectedGpu];
                    const char* gpPrev = locale::T("(select sensor)");
                    for (const auto& o : gg.coreClockOpts) {
                        if (strcmp(g_Config.gpuCoreFreqPath, o.second.c_str()) == 0) {
                            gpPrev = o.first.c_str();
                            break;
                        }
                    }
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::BeginCombo("##gpclkcombo", gpPrev)) {
                        for (const auto& o : gg.coreClockOpts) {
                            bool isSel = (strcmp(g_Config.gpuCoreFreqPath, o.second.c_str()) == 0);
                            if (ImGui::Selectable(o.first.c_str(), isSel))
                                snprintf(g_Config.gpuCoreFreqPath, sizeof(g_Config.gpuCoreFreqPath), "%s", o.second.c_str());
                            if (isSel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }
                    if (gg.coreClockOpts.empty() && !g_lhwmInitFinished.load(std::memory_order_acquire))
                        ImGui::TextColored(ImVec4(.55f,.55f,.58f,1), "%s", locale::T("(loading…)"));
                    else if (gg.coreClockOpts.empty())
                        ImGui::TextColored(ImVec4(.85f,.45f,.35f,1), "%s",
                            locale::T("  No GPU core clock sensors for this GPU."));
                    ImGui::Unindent();
                }
            }
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_APPEARANCE) {
            RtlSectionTitle(locale::T("POSITION"));
            ImGui::Spacing();
            int prevPos = g_Config.position;
            if (locale::IsRtl()) {
                // Stack vertically in RTL — horizontal SameLine rows fight mirrored radios.
                RtlRadioButton(locale::T("Top Right"), &g_Config.position, POS_TOP_RIGHT);
                RtlRadioButton(locale::T("Top Center"), &g_Config.position, POS_TOP_CENTER);
                RtlRadioButton(locale::T("Top Left"), &g_Config.position, POS_TOP_LEFT);
                RtlRadioButton(locale::T("Bottom Right"), &g_Config.position, POS_BOTTOM_RIGHT);
                RtlRadioButton(locale::T("Bottom Center"), &g_Config.position, POS_BOTTOM_CENTER);
                RtlRadioButton(locale::T("Bottom Left"), &g_Config.position, POS_BOTTOM_LEFT);
            } else {
                RtlRadioButton(locale::T("Top Left"), &g_Config.position, POS_TOP_LEFT);
                ImGui::SameLine(0, 16);
                RtlRadioButton(locale::T("Top Center"), &g_Config.position, POS_TOP_CENTER);
                ImGui::SameLine(0, 16);
                RtlRadioButton(locale::T("Top Right"), &g_Config.position, POS_TOP_RIGHT);
                RtlRadioButton(locale::T("Bottom Left"), &g_Config.position, POS_BOTTOM_LEFT);
                ImGui::SameLine(0, 16);
                RtlRadioButton(locale::T("Bottom Center"), &g_Config.position, POS_BOTTOM_CENTER);
                ImGui::SameLine(0, 16);
                RtlRadioButton(locale::T("Bottom Right"), &g_Config.position, POS_BOTTOM_RIGHT);
            }
            if (g_Config.position != prevPos) {
                g_Config.customX = -1.0f;
                g_Config.customY = -1.0f;
            }
            RtlMutedText(locale::T("Hold CTRL to drag or right-click overlay"));

            ImGui::Spacing(); ImGui::Spacing();
            RtlSectionTitle(locale::T("LAYOUT"));
            ImGui::Spacing();
            RtlRadioButton(locale::T("  Vertical (default)"), &g_Config.layoutStyle, LAYOUT_VERTICAL);
            RtlRadioButton(locale::T("  Horizontal compact"), &g_Config.layoutStyle, LAYOUT_HORIZONTAL);
            RtlRadioButton(locale::T("  Steam-like bar"), &g_Config.layoutStyle, LAYOUT_STEAM);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T(
                    "Black bar with Steam-style FPS / CPU / GPU labels.\n"
                    "Same stats as horizontal compact (temps, VRAM/RAM detail, process name).\n"
                    "At 100% size, text matches vertical/horizontal scale."));
            ImGui::Spacing();
            RtlSectionTitle(locale::T("Overlay size"));
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderInt("##ovscale", &g_Config.overlayScale, 50, 200, "%d%%");
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T(
                    "Text and spacing scale for vertical, horizontal, and Steam-like layouts.\n"
                    "Hold CTRL on the overlay and drag to move."));

            ImGui::Spacing(); ImGui::Spacing();
            RtlCheckbox(locale::T("No background (text only)"), &g_Config.transparentBackground);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Render overlay text without a background panel."));
            RtlSectionTitle(locale::T("Background opacity"));
            ImGui::BeginDisabled(g_Config.transparentBackground);
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderInt("##opac", &g_Config.opacity, 0, 100, "%d%%");
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                TooltipWrapped(locale::T("Background transparency for all layouts (0%% = invisible, default 85%%)."));
            RtlSectionTitle(locale::T("Text opacity"));
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderInt("##txtopac", &g_Config.textOpacity, 20, 100, "%d%%");
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Overlay text transparency (independent of background)."));
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_COLORS) {
            OverlayTheme& th = g_Config.theme;

            RtlSectionTitle(locale::T("FONT"));
            ImGui::Spacing();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##ovfont", locale::T(OverlayFontName(g_Config.overlayFont)))) {
                for (int i = 0; i < OverlayFontCount(); i++) {
                    const bool sel = g_Config.overlayFont == i;
                    if (ImGui::Selectable(locale::T(OverlayFontName(i)), sel) && !sel) {
                        g_Config.overlayFont = i;
                        g_fontsNeedReload = true;  // rebuilt by the main loop before the next frame
                    }
                    if (sel) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            RtlMutedText(locale::T("Overlay font (the settings window keeps its own)."));
            RtlRadioButton(locale::T("No text effect"), &g_Config.textEffect, TEXT_EFFECT_NONE);
            RtlRadioButton(locale::T("Shadow"), &g_Config.textEffect, TEXT_EFFECT_SHADOW);
            RtlRadioButton(locale::T("Outline"), &g_Config.textEffect, TEXT_EFFECT_OUTLINE);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Dark edge around overlay text, readable over bright scenes even with no background."));

            ImGui::Spacing(); ImGui::Spacing();
            RtlSectionTitle(locale::T("COLORS"));
            ImGui::Spacing();
            auto colorRow = [](const char* labelKey, uint32_t* rgb) {
                float col[3] = { ((*rgb >> 16) & 0xFF) / 255.f, ((*rgb >> 8) & 0xFF) / 255.f, (*rgb & 0xFF) / 255.f };
                ImGui::PushID(labelKey);
                if (ImGui::ColorEdit3("##c", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
                    auto ch = [](float f) { return (uint32_t)(f * 255.f + 0.5f) & 0xFF; };
                    *rgb = (ch(col[0]) << 16) | (ch(col[1]) << 8) | ch(col[2]);
                }
                ImGui::SameLine();
                ImGui::TextUnformatted(locale::T(labelKey));
                ImGui::PopID();
            };
            if (ImGui::BeginTable("##colors", 2, ImGuiTableFlags_SizingStretchSame)) {
                struct Row { const char* label; uint32_t* rgb; };
                const Row rows[] = {
                    { "Normal values", &th.normal },   { "Good FPS", &th.good },
                    { "Warning", &th.warn },           { "Critical", &th.critical },
                    { "Power (W)", &th.power },        { "Fan (RPM)", &th.fan },
                    { "Graphs", &th.graph },           { "Time", &th.time },
                    { "Process name", &th.process },   { "FPS label", &th.labelFps },
                    { "CPU label", &th.labelCpu },     { "GPU label", &th.labelGpu },
                };
                for (const Row& r : rows) {
                    ImGui::TableNextColumn();
                    colorRow(r.label, r.rgb);
                }
                ImGui::EndTable();
            }
            RtlMutedText(locale::T("FPS / CPU / GPU label colors are used by the Steam-like bar."));

            ImGui::Spacing(); ImGui::Spacing();
            RtlSectionTitle(locale::T("THRESHOLDS"));
            ImGui::Spacing();
            // Slider format such as "Warning > %d%%". ImGui fills in the number itself, so in RTL
            // languages the format cannot go through locale::T (shaping would scramble "%d"):
            // there it is built in visual order around the shaped word, "%d%% < <word>".
            auto rangeFmt = [](const char* word, const char* op, const char* value) -> std::string {
                if (!locale::IsRtl())
                    return locale::T((std::string(word) + " " + op + " " + value).c_str());
                return std::string(value) + " " + (op[0] == '<' ? ">" : "<") + " " + locale::T(word);
            };
            auto rangeRow = [&](const char* id, const char* labelKey, int* warn, int* crit, int lo, int hi,
                                const char* firstWord, const char* secondWord, const char* op, const char* value) {
                const std::string f1 = rangeFmt(firstWord, op, value);
                const std::string f2 = rangeFmt(secondWord, op, value);
                ImGui::SetNextItemWidth(-1);
                ImGui::DragIntRange2(id, warn, crit, 0.25f, lo, hi, f1.c_str(), f2.c_str(), ImGuiSliderFlags_AlwaysClamp);
                RtlMutedText(locale::T(labelKey));
            };
            rangeRow("##thr_fps", "FPS: critical below the first value, warning below the second",
                     &th.fpsWarn, &th.fpsGood, 1, 1000, "Critical", "Warning", "<", "%d");
            rangeRow("##thr_load", "Usage % (CPU, GPU, RAM, VRAM)",
                     &th.loadWarn, &th.loadCritical, 1, 100, "Warning", "Critical", ">", "%d%%");
            rangeRow("##thr_cpu", "CPU temperature (°C)",
                     &th.cpuTempWarn, &th.cpuTempCritical, 20, 120, "Warning", "Critical", ">", "%d°");
            rangeRow("##thr_gpu", "GPU temperature (°C)",
                     &th.gpuTempWarn, &th.gpuTempCritical, 20, 120, "Warning", "Critical", ">", "%d°");

            ImGui::Spacing();
            if (ImGui::Button(locale::T("Reset colors and thresholds"), ImVec2(-1, 0)))
                th = OverlayTheme{};
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_TRAY) {
            RtlSectionTitle(locale::T("TRAY ICONS"));
            ImGui::Spacing();
            RtlCheckbox(locale::T("  Show live stats in the system tray"), &g_Config.trayIcons);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("The values are drawn as numbers in the notification area, so you can see them at a glance without the overlay."));

            if (!g_Config.trayIcons) ImGui::BeginDisabled();
            ImGui::Spacing();
            RtlRadioButton(locale::T("One icon (hover to see all stats)"), &g_Config.trayMode, TRAY_MODE_COMBINED);
            RtlRadioButton(locale::T("One icon per stat"), &g_Config.trayMode, TRAY_MODE_SEPARATE);
            if (g_Config.trayMode == TRAY_MODE_COMBINED) {
                ImGui::Indent(16.f);
                const int shown = g_Config.trayStat[g_Config.trayPrimary] ? g_Config.trayPrimary : -1;
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##trayprimary", shown >= 0 ? locale::T(TrayStatName(shown)) : locale::T("(pick a stat below)"))) {
                    for (int s = 0; s < TRAY_STAT_COUNT; s++) {
                        if (!g_Config.trayStat[s]) continue;
                        if (ImGui::Selectable(locale::T(TrayStatName(s)), s == g_Config.trayPrimary))
                            g_Config.trayPrimary = s;
                    }
                    ImGui::EndCombo();
                }
                RtlMutedText(locale::T("Number shown on the icon; the tooltip lists every stat ticked below."));
                ImGui::Unindent(16.f);
            }

            ImGui::Spacing(); ImGui::Spacing();
            RtlSectionTitle(locale::T("STATS"));
            ImGui::Spacing();
            if (ImGui::BeginTable("##traystats", 2, ImGuiTableFlags_SizingStretchSame)) {
                for (int s = 0; s < TRAY_STAT_COUNT; s++) {
                    ImGui::TableNextColumn();
                    ImGui::PushID(s);
                    const char* hint = nullptr;
                    if (s == TRAY_CPU_CLOCK && !g_Config.cpuFreqPath[0]) hint = "(set on Frequency page)";
                    if (s == TRAY_GPU_CLOCK && !g_Config.gpuCoreFreqPath[0]) hint = "(set on Frequency page)";
                    if (s == TRAY_BATTERY && !g_battery.present) hint = "(no battery)";
                    if (hint)
                        RtlCheckboxHint(locale::T(TrayStatName(s)), &g_Config.trayStat[s], locale::T(hint),
                                        ImVec4(.55f, .55f, .58f, 1));
                    else
                        RtlCheckbox(locale::T(TrayStatName(s)), &g_Config.trayStat[s]);
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            RtlMutedText(locale::T("Numbers turn to your warning / critical colors (Colors page)."));

            ImGui::Spacing(); ImGui::Spacing();
            RtlSectionTitle(locale::T("OPTIONS"));
            ImGui::Spacing();
            RtlCheckbox(locale::T("  Dark background behind the number"), &g_Config.trayBackground);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Off: the number gets a thin dark outline instead, for a cleaner look on dark taskbars."));
            RtlCheckbox(locale::T("  Start with the overlay hidden (tray icons only)"), &g_Config.trayOnly);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Show it again from the tray menu or with the toggle hotkey."));
            if (!g_Config.trayIcons) ImGui::EndDisabled();

            ImGui::Spacing();
            RtlMutedText(locale::T("Windows may put new icons in the hidden icons area (^). Drag them onto the taskbar, or turn them on in Settings > Personalization > Taskbar > Other system tray icons."));
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_TEMPERATURE) {
            RtlSectionTitle(locale::T("TEMPERATURE"));
            ImGui::Spacing();
            int tempUnit = g_Config.useFahrenheit ? 1 : 0;
            if (locale::IsRtl()) {
                RtlRadioButton(locale::T("Celsius"), &tempUnit, 0);
                if (tempUnit == 0) g_Config.useFahrenheit = false;
                RtlRadioButton(locale::T("Fahrenheit"), &tempUnit, 1);
                if (tempUnit == 1) g_Config.useFahrenheit = true;
            } else {
                if (RtlRadioButton(locale::T("Celsius"), &tempUnit, 0)) g_Config.useFahrenheit = false;
                ImGui::SameLine(0,24);
                if (RtlRadioButton(locale::T("Fahrenheit"), &tempUnit, 1)) g_Config.useFahrenheit = true;
            }
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_HOTKEYS) {
            RtlSectionTitle(locale::T("HOTKEYS"));
            ImGui::Spacing();
            DrawHotkeyRow("Toggle:", 1, g_Config.toggleKey);
            DrawHotkeyRow("Exit:", 2, g_Config.exitKey);
            DrawHotkeyRow("Reset lows:", 3, g_Config.resetStatsKey, true);
            RtlMutedText(locale::T("Reset lows clears the 1% / 0.1% low history (e.g. after a loading screen)."));
            ImGui::Spacing();
            DrawHotkeyRow("Settings:", 4, g_Config.settingsKey, true);
            RtlMutedText(locale::T("Opens the settings from the overlay, and starts the overlay from the settings."));
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_STARTUP) {
            RtlSectionTitle(locale::T("STARTUP"));
            ImGui::Spacing();
            // The setting lives in Task Scheduler, not config.ini: ask it once.
            static bool startWithWindows = IsStartWithWindowsEnabled();
            static bool startupFailed = false;
            if (RtlCheckbox(locale::T("  Start with Windows"), &startWithWindows)) {
                startupFailed = !SetStartWithWindows(startWithWindows);
                startWithWindows = IsStartWithWindowsEnabled();
            }
            if (startupFailed)
                ImGui::TextColored(ImVec4(.9f,.4f,.2f,1), "%s", locale::T("Could not change the startup setting."));
            RtlMutedText(locale::T("Starts FPS Hayavite when you sign in, with the overlay already running."));
            ImGui::Spacing();
            RtlCheckbox(locale::T("  Start overlay immediately"), &g_Config.autoStart);
            if (ImGui::IsItemHovered())
                TooltipWrapped(locale::T("Skip this window and start the overlay directly next time"));
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_LANGUAGE) {
            RtlSectionTitle(locale::T("LANGUAGE"));
            ImGui::Spacing();
            struct LangOpt { const char* code; const char* labelKey; };
            static const LangOpt kLangs[] = {
                { "en-US", "English" },
                { "zh-CN", "Simplified Chinese" },
                { "ar",    "Arabic" },
                { "fa",    "Persian" },
                { "fr",    "French" },
                { "nl",    "Dutch" },
                { "de",    "German" },
                { "it",    "Italian" },
                { "es",    "Spanish" },
                { "pt-BR", "Portuguese" },
                { "pt-PT", "Portuguese (Portugal)" },
                { "ja",    "Japanese" },
                { "ko",    "Korean" },
                { "ru",    "Russian" },
                { "pl",    "Polish" },
                { "tr",    "Turkish" },
            };
            int langIdx = 0;
            bool matched = false;
            for (int i = 0; i < (int)(sizeof(kLangs) / sizeof(kLangs[0])); ++i) {
                if (_stricmp(g_Config.language, kLangs[i].code) == 0) {
                    langIdx = i;
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                for (int i = 0; i < (int)(sizeof(kLangs) / sizeof(kLangs[0])); ++i) {
                    const char* code = kLangs[i].code;
                    const size_t n = strlen(code);
                    size_t primaryLen = n;
                    for (size_t k = 0; k < n; ++k) {
                        if (code[k] == '-' || code[k] == '_') { primaryLen = k; break; }
                    }
                    if (_strnicmp(g_Config.language, code, (int)primaryLen) == 0 &&
                        (g_Config.language[primaryLen] == '\0' ||
                         g_Config.language[primaryLen] == '-' ||
                         g_Config.language[primaryLen] == '_')) {
                        langIdx = i;
                        break;
                    }
                }
            }
            for (int i = 0; i < (int)(sizeof(kLangs) / sizeof(kLangs[0])); ++i) {
                if (RtlRadioButton(locale::T(kLangs[i].labelKey), &langIdx, i))
                    ApplyLanguage(kLangs[i].code);
            }
        }
        else if (g_Config.settingsTab == SETTINGS_TAB_ABOUT) {
            RtlSectionTitle(locale::T("DETECTED HARDWARE"));
            ImGui::Spacing();
            RtlLabeledValue("CPU:  ", g_cpuName);
            RtlLabeledValue("GPU:  ", g_gpuName);
            ImGui::Spacing(); ImGui::Spacing();
            if (ImGui::Button(locale::T("View on GitHub"), ImVec2(-1, 0)))
                ShellExecuteA(nullptr, "open", "https://github.com/aneeskhan47/fps-overlay",
                              nullptr, nullptr, SW_SHOWNORMAL);
            if (ImGui::Button(locale::T("Buy me a coffee"), ImVec2(-1, 0)))
                ShellExecuteA(nullptr, "open", "https://ko-fi.com/aneeskhan47",
                              nullptr, nullptr, SW_SHOWNORMAL);
            ImGui::Spacing();
            DrawDeveloperAttributionLine();
        }

        ImGui::EndChild();
    };

    // Dear ImGui has no RTL layout mode — mirror by explicit widths:
    // LTR: [nav | page]   RTL: [page | nav]
    if (!rtl) {
        drawSidebar();
        ImGui::SameLine(0, gap);
        drawPage(pageW);
    } else {
        drawPage(pageW);
        ImGui::SameLine(0, gap);
        drawSidebar();
    }

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(.12f,.56f,.37f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,  ImVec4(.16f,.68f,.44f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,   ImVec4(.10f,.48f,.32f,1));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8);
    const bool lhwmBusy = !g_lhwmInitFinished.load(std::memory_order_acquire);
    const char* startBtnLabel = lhwmBusy
        ? locale::T("Initializing LibreHardwareMonitor…")
        : locale::T("Start Overlay");
    ImGui::BeginDisabled(lhwmBusy);
    if (ImGui::Button(startBtnLabel, ImVec2(ImGui::GetContentRegionAvail().x, 42)))
        g_Pending = CMD_START_OVERLAY;
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::End(); // ##cfg
    Present(0.08f, 0.08f, 0.10f, 1);
}
