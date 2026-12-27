<p align="center">
  <img src="screenshots/banner.png" alt="FPS Hayavite" width="100%">
</p>

<p align="center">
  <b>100% open source. No ads. No Subscriptions. No telemetry. No proprietary components. No source withheld.</b>
  <br>
  <a href="https://ko-fi.com/aneeskhan47)">☕ Support on Ko-fi</a>
</p>

# FPS Hayavite - Lightweight Game Performance Monitor - Anti-cheat safe

A lightweight, no-bloat FPS overlay for Windows. Just stats on your screen while gaming — nothing else.

*Hayavite* blends the Japanese *hayai* (速い) and the French *vite*, both meaning **fast**.

![Size](https://img.shields.io/badge/size-~9MB-brightgreen) ![Platform](https://img.shields.io/badge/platform-Windows-blue) ![License](https://img.shields.io/badge/license-GNU%20GPLv3-green) ![Version](https://img.shields.io/badge/version-v2.0.0-blue)

> [!WARNING]
> **Official Distribution Only:** This GitHub repository (<https://github.com/aneeskhan47/fps-overlay>) is the **only official and authorized source** for FPS Hayavite.

> ⭐ If you like FPS Hayavite, please leave a star. It supports the project and keeps it growing. Thank you! ⭐

---

> [!Important]
> <details>
> <summary>Read Important Information Regarding Antivirus's False Positives</summary> 
>
> #### This happens relatively frequently with specialized system tools for some key reasons:
>
> - **LibHardwareMonitor**: FPS Hayavite makes use of the [LibHardwareMonitor](https://github.com/LibreHardwaRemonitor/LibreHardwareMonitor) library to pull hardware information like your CPU temperature and GPU usage on the fly. Since this library deals directly with hardware drivers and low level system APIs heuristic based scanners such as VirusTotal often flag this as "suspicious" or "malicious behavior" since it mimics the way certain malicious software interacts with the internal system.
> - **Overlay Injection**: Since the application needs to draw an overlay ontop of your currently open windows, such as your games, certain AV scanners misinterpret this as "code injection" which is what is often flagged by AI driven security vendors.
> - **Unsigned Binaries:** The source for the application is open-source and as the executable itself is currently unsigned with a very expensive commercial certificate, a number of smaller, more sensitive AV engines are quick to "flag it as high confidence" risk since the publisher is "unknown".
>
> The easiest way for you to verify this is to examine the source code for yourself:
>
> All the code is open source here on github repo, here you can verify how the data is handled, and here you can see how its interface with the LibHardwareMonitor library. In the worst case scenario and even if you are worried, you can even build the application yourself directly on your machine.
> </details>

> [!CAUTION]
> #### Fullscreen display modes are not supported\*
> Games require **Borderless**/**Borderless Windowed**/**Borderless Fullscreen** mode to be enabled via in-game display settings in order for FPS Hayavite to show above the game window.
>
> FPS Hayavite will only work in **windowed fullscreen mode** and **windowed borderless fullscreen mode**, but will not work in true **fullscreen mode** or **exclusive fullscreen mode**. True **fullscreen mode** and **exclusive fullscreen mode** on desktop means that other computer applications cannot be displayed over the application that’s in **fullscreen mode** and **exclusive fullscreen mode**.

---

## Features

- **FPS** — Real in-game framerate captured with Intel **PresentMon**'s PresentData library (DirectX 9–12, OpenGL, Vulkan)
- **Frame time & lows** — Optional **frame time (ms)**, **1% / 0.1% low FPS** (99th / 99.9th percentile frame time over the last 5–120 s, resettable with a hotkey) and a **frame time graph**
- **CPU** — Usage, temperature, optional **power draw (W)**, optional **fan speed (RPM)**, and optional **clock (MHz)** with a minimal sparkline; pick the LHWM clock sensor in settings
- **GPU** — Usage, temperature, optional **power draw (W)**, and optional **fan speed (RPM)** (NVIDIA, AMD, Intel) read natively through each vendor's own driver library (**NVML** for NVIDIA, **ADLX** for AMD RDNA and newer, **IGCL** for Intel Arc and newer), plus **D3DKMT** and **PDH** (the same counters Task Manager uses, so NVIDIA usage matches it too), with **LibreHardwareMonitor** as fallback for older GPUs
- **GPU core clock** — Optional **core frequency (MHz)** with a minimal sparkline; pick the native clock or an LHWM clock sensor for the **selected GPU**
- **Multi-GPU** — Detect all GPUs (listed instantly from DXGI) and choose which one to monitor
- **VRAM** — Memory usage as percent and used / total GB, percent only, or GB only
- **RAM** — System memory usage as percent and used / total GB, percent only, or GB only
- **Battery** — Optional charge level and AC / charging state on laptops
- **Three layouts** — **Vertical** stack, **horizontal** compact one-liner, or a **Steam-style** bar
- **Colors, font and thresholds** — Pick every overlay color (values, warning / critical, labels, power, fan, graphs, time, process), the warning / critical thresholds for FPS, usage and CPU / GPU temperature, the overlay font, and a shadow or outline for readability
- **Several GPUs at once** — Besides the selected GPU, show any other GPUs (e.g. an iGPU or a second card) as GPU2, GPU3... with usage, temperature and VRAM
- **Live tray icons** — Show any stat (FPS, CPU / GPU usage, temperature, power, clock, fan, VRAM, RAM, battery) as a number in the system tray: one icon with every stat in its tooltip, or one icon per stat, colored by your warning / critical thresholds. Can run with the overlay hidden (tray icons only)
- **Refresh rate** — Choose how often stats are read (1–10 s), with a separate rate for LibreHardwareMonitor sensors; FPS always stays live
- **Start with Windows** — Optional; starts the overlay when you sign in, without a UAC prompt (uses Task Scheduler)
- **Temperature units** — Celsius or Fahrenheit
- **Process label** — Shows which process is used for the FPS / game name line
- **Position & opacity** — Corners or drag-to-place; opacity for the overlay
- **Persistent settings** — Saved next to the executable (`config.ini`)
- **Fully click-through** — Does not steal mouse focus from games
- **Custom hotkeys** — Toggle visibility and exit (default: **Insert** and **End**), optional reset of the FPS lows, optional switch between settings and overlay
- **System tray** — Minimized when running in the background
- **CTRL + drag / CTRL + right-click menu** — Move the overlay or open hide / settings / exit without affecting other apps
- **Localization With RTL Support** — Supports 16 languages with RTL support for Arabic, Persian, Urdu, and other RTL languages.
- **Lightweight** — Redraws only when a value changes; no installer, no background services, no bloat, ~9 MB portable folder

## Screenshots

| Main Settings | Vertical layout |
|:---:|:---:|
| ![Main Settings](screenshots/main_settings.png) | ![Vertical layout](screenshots/vertical_layout.png) |

| Horizontal compact | Steam-like layout |
|:---:|:---:|
| ![Horizontal compact](screenshots/horizontal_layout.png) | ![Steam-like layout](screenshots/steamlike_layout.png) |

## Why I Built This

I wanted a simple FPS overlay. That's it. Just FPS, CPU, GPU, RAM stats on my screen while gaming. Somehow this turned into a mass-uninstall session when I realized every existing solution came with baggage:

### What I tried and why I gave up:

| Tool | Why I Ditched It |
|------|------------------|
| **Xbox Game Bar** | Uninstalled it ages ago for performance reasons, now Windows won't let me reinstall it. Classic. |
| **NVIDIA GeForce Experience / Shadowplay / NVIDIA App** | I just want an FPS counter, not a 500MB "gaming platform" that wants to optimize my games, record everything, and run 3 background services. |
| **MSI Afterburner** | Powerful, yes. But I don't need overclocking tools, fan curves, voltage controls, and hardware monitoring graphs. I just want to see my FPS. |
| **NZXT CAM** | Came with my AIO, immediately became system tray bloatware that phones home and wants to "enhance my gaming experience." |
| **Steam Overlay** | Would be fine if more than 5% of my library was on Steam. |
| **Overwolf** | Still not sure what this actually does besides slow everything down and show ads. |
| **RivaTuner** | The OG, respect. But it's 2026 and I still don't need 90% of what it offers. |
| **Fraps** | Last updated in 2013. Enough said. |

### So I built my own:

- **~9MB total** — Single .exe plus bundled DLLs, no installer, no background services
- **C++ with DirectX 11 + Dear ImGui** — As lightweight as it gets
- **No account required. No telemetry. No "gaming optimization" features. No social integration. No ads. Just stats.**

## Download

Grab the latest release from the [Releases](../../releases) page.

Or build it yourself [(see below)](#building-from-source).

## Usage

1. Run the *FPSHayavite.exe* (Administrator required)
   1. It will prompt you to install PawnIO if it's not already installed or update it if it's outdated.
   2. You must restart your computer after the installation or updating PawnIO for FPS Hayavite to work.   
> [!NOTE]
> PawnIO is a driver that is required for LibreHardwareMonitor to work which FPS Hayavite relies on to get CPU stats (and GPU stats the native sources cannot provide). It is also used by the popular tools like OpenRGB. You can learn more about PawnIO [here](https://pawnio.eu/).
2. Select which stats you want to display (and, on the **Tray Icons** page, which ones to show live in the system tray)
3. Choose your position, layout, colors, and hotkeys
4. Click **Start Overlay**
5. Game on!

### Controls

| Action | How |
|--------|-----|
| Move overlay | Hover over overlay + hold **CTRL** + drag |
| Right-click menu | Hover over overlay + hold **CTRL** + right-click |
| Toggle visibility | Your configured hotkey (default: **Insert**) |
| Exit | Your configured hotkey (default: **End**) |
| Reset 1% / 0.1% lows | Your configured hotkey (not set by default) |
| Switch between settings and overlay | Your configured hotkey (not set by default) |
| Settings / show / exit | Tray icon menu |

> **Note:** The overlay only responds to CTRL when your mouse is hovering over it, so it won't interfere with CTRL shortcuts in other applications.

## Why PresentMon? Why Admin?

There are basically 3 ways to get real game FPS:

| Method | How it works | Downsides |
|--------|--------------|-----------|
| **DLL Injection** (RivaTuner/Afterburner) | Hooks directly into the game's graphics calls | Can trigger anti-cheat bans or crash games |
| **Vendor Hooks** (NVIDIA/AMD overlays) | Built into their drivers | Comes with hundreds of MB of bloatware and background services |
| **PresentMon** (Intel, open source) | Listens to the frame events Windows itself records whenever any process presents a frame | Requires admin privileges |

FPS Hayavite uses Intel's **PresentMon** (its PresentData library, the same frame analysis behind PresentMon, CapFrameX and many benchmarking tools) because it is:

- **Anti-cheat safe** — Doesn't touch game processes at all
- **Universal** — Works with DirectX 9/10/11/12, OpenGL, and Vulkan games
- **No injection** — Nothing gets loaded into the game
- **Accurate** — Real per-frame timings, which is what makes **frame time** and **1% / 0.1% lows** possible

The tradeoff is admin: Windows only lets elevated apps read other processes' frame events, for security reasons. The hardware sensors (through LibreHardwareMonitor and PawnIO) need it too. Same reason PresentMon and CapFrameX need admin — it's a Windows security requirement, not a design choice.

### Graphics API Compatibility

| Graphics API | Supported |
|--------------|-----------|
| DirectX 12 | ✅ Yes |
| DirectX 11 | ✅ Yes |
| DirectX 10/10.1 | ✅ Yes |
| DirectX 9 | ✅ Yes |
| OpenGL | ✅ Yes |
| Vulkan | ✅ Yes |

## Building from Source

### Requirements

- Windows 10/11
- Visual Studio 2022+ Build Tools (with C++ workload)

### Build

```bash
git clone https://github.com/aneeskhan47/fps-overlay.git
cd fps-overlay
build-msvc.bat
```

The output is `build\overlay\FPSHayavite.exe` along with required DLLs.

### Tests

```bash
run-tests.bat            # build and run all unit tests
run-tests.bat Config     # only tests whose name contains "Config"
```

Unit tests (`tests\`, self-contained, no extra dependency) cover the UI-free code: config.ini load/save and v1.x migration, sensor-name rules, GPU selection, frame time and 1% / 0.1% low math, stat formatting, tray icon text and tooltips, AMD / Intel GPU counter rates, version and date parsing.

### Dependencies (included)

- [Dear ImGui](https://github.com/ocornut/imgui) — Immediate mode GUI
- [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) — Cross-vendor hardware monitoring
- [lhwm-cpp-wrapper](https://gitlab.com/OpenRGBDevelopers/lhwm-wrapper) — C++ wrapper for LibreHardwareMonitor
- [AMD ADLX](https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) — AMD GPU telemetry (headers, MIT)
- [Intel IGCL](https://github.com/intel/drivers.gpu.control-library) — Intel GPU telemetry (header and loader)
- [RTLScript](https://github.com/neondigital/RTLScript) — RTLScript library for RTL language support.
- [PresentMon](https://github.com/GameTechDev/PresentMon) (PresentData, v2.3.1, MIT) — Game frame capture and analysis
- DirectX 11 SDK (Windows SDK)

## Project Structure

```
fps-overlay/
├── src/
│   ├── main.cpp        # Startup, main loop, shutdown
│   ├── app/            # Window + D3D11 + tray, live stat tray icons, PawnIO setup, update check, shared app state
│   ├── config/         # Settings and config.ini persistence
│   ├── core/           # Pure logic (formatting, sensor names, GPU selection, parsing) — unit tested
│   ├── stats/          # CPU usage, WMI temperature, LHWM scan, GPU/CPU sensors, live readings
│   ├── fps/            # Game FPS capture (PresentMon PresentData) and FPS window math
│   ├── gpu/            # Native GPU telemetry (NVML, ADLX, IGCL, D3DKMT, PDH)
│   ├── ui/             # Theme, shared widgets, settings window, overlay layouts
│   ├── locale/         # Translations and RTL text shaping
│   └── resource.rc     # Windows resources (icon, version info)
├── tests/              # Unit tests (FPSHayaviteTests.vcxproj)
├── libs/
│   ├── imgui/          # Dear ImGui library
│   ├── lhwm/           # LibreHardwareMonitor wrapper
│   ├── adlx/           # AMD ADLX headers (AMD GPU telemetry)
│   ├── igcl/           # Intel IGCL header and loader (Intel GPU telemetry)
│   ├── RTLScript/      # Arabic / Persian text shaping
│   └── PresentMon/     # Intel PresentMon PresentData (FPS capture)
├── build/              # Build output
│   ├── overlay/        # Release binaries (from build-msvc.bat)
│   │   ├── FPSHayavite.exe
│   │   ├── lhwm-wrapper.dll
│   │   └── LibreHardwareMonitorLib.dll
│   └── config.ini      # Settings (created on first run, next to FPSHayavite.exe)
├── locales/            # Translations (16 languages, copied next to the exe)
├── icon.ico            # Application icon
├── build-msvc.bat      # Build script
├── run-tests.bat       # Build and run the unit tests
├── FPSHayavite.vcxproj # Visual Studio project
└── README.md
```

## Tech Stack

- **Language:** C++20
- **Build:** MSVC (Visual Studio Build Tools)
- **Graphics:** DirectX 11
- **UI:** Dear ImGui
- **FPS Tracking:** Intel PresentMon's PresentData library (frame time, 1% / 0.1% lows)
- **CPU Stats:** LibreHardwareMonitor
- **GPU Stats:** NVML (NVIDIA), ADLX (AMD), IGCL (Intel), D3DKMT adapter perf data and PDH GPU counters (vendor neutral), LibreHardwareMonitor as fallback
- **Windowing:** Win32 API (layered transparent window, live tray icons)

## Credits

- [aneeskhan47](https://github.com/aneeskhan47) - Creator and maintainer
- [contributors](https://github.com/aneeskhan47/fps-overlay/graphs/contributors) - Contributors
- [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) - LibreHardwareMonitor library
- [lhwm-cpp-wrapper](https://gitlab.com/OpenRGBDevelopers/lhwm-wrapper) - C++ wrapper for LibreHardwareMonitor
- [RTLScript](https://github.com/neondigital/RTLScript) - RTLScript library for RTL language support.
- [PresentMon](https://github.com/GameTechDev/PresentMon) - Intel PresentMon PresentData library for frame capture.
- [AMD ADLX](https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) - AMD GPU telemetry.
- [Intel IGCL](https://github.com/intel/drivers.gpu.control-library) - Intel GPU telemetry.
- [Dear ImGui](https://github.com/ocornut/imgui) - User interface.

## Security, Privacy & Transparency

FPS Hayavite is designed to be a lightweight, privacy-friendly monitoring application. However, hardware monitoring on Windows sometimes requires access to low-level system interfaces. We believe users should understand what the application does, what permissions it requires, and the potential security implications before using it.

### Kernel Driver (PawnIO)

FPS Hayavite uses [PawnIO](https://github.com/namazso/PawnIO), an open-source hardware-access project, for certain low-level hardware monitoring operations, including CPU temperature readings.

PawnIO is not a proprietary driver developed specifically for FPS Hayavite. It is an independently maintained project that is also used by other hardware monitoring and control applications, including [OpenRGB](https://openrgb.org/).

Using an established, shared project allows FPS Hayavite to access hardware interfaces without implementing and maintaining its own custom kernel-mode driver.

**Why is it necessary?**

Some hardware sensors are not exposed through standard Windows APIs. Accessing them can require lower-level hardware interfaces that aren't available to ordinary user-mode applications.

**Security considerations:**

- PawnIO uses a Windows kernel-mode driver, which requires administrator privileges to install and operate.
- Kernel-mode drivers run with elevated privileges and expand the system's attack surface.
- Vulnerabilities in kernel-mode components can potentially have system-wide security implications.
- Users should only install drivers obtained from trusted sources.
- Anti-cheat software and Windows security policies may block hardware monitoring drivers. Compatibility cannot be guaranteed across all games and anti-cheat versions.

Widespread adoption does not automatically make a kernel-mode driver risk-free. PawnIO remains a third-party dependency, and users should understand the associated security trade-offs.

### User Consent

Installing a kernel-mode driver is a meaningful security decision, not an ordinary application permission.

FPS Hayavite should clearly communicate when PawnIO is required, why it is needed, and which monitoring features depend on it.

Administrator privileges are requested for driver installation and related operations. Users should understand these requirements before proceeding.

### Anti-Cheat Compatibility

FPS Hayavite uses PresentMon-based frame-time monitoring rather than injecting code into game processes to capture FPS data.

However, hardware monitoring components such as PawnIO operate independently of FPS capture and may be subject to restrictions imposed by anti-cheat software.

We cannot guarantee compatibility with every anti-cheat system, game, or future update. If a game or anti-cheat system blocks a monitoring component, users should respect that restriction rather than attempting to bypass it.

### Privacy

FPS Hayavite is designed to perform monitoring locally.

- No account registration required.
- No subscription.
- No advertisements.
- No intentional collection or transmission of personal usage data or hardware telemetry.
- No cloud dependency for normal monitoring functionality.

### Open Source & Supply Chain

FPS Hayavite is publicly available under the GPL-3.0 license.

Users and developers are welcome to inspect the source code, review dependencies, report security issues, and contribute improvements.

We recognize that publishing source code alone does not guarantee software security. Third-party dependencies, prebuilt binaries, release integrity, and driver updates are equally important parts of maintaining a trustworthy application.

We aim to continuously improve dependency management, release verification, and security transparency.

For security-related concerns, please report vulnerabilities privately to the maintainer rather than publicly disclosing exploitable details.

## AI-Assisted Development

FPS Hayavite is developed with the assistance of AI tools, including AI-assisted code generation and problem-solving.

I believe AI is a legitimate development tool, just like IDEs, code completion, libraries, frameworks, and other tools that help developers work more efficiently.

However, AI assistance does not replace my responsibility as the developer and maintainer of this project.

I take responsibility for the codebase, including:

- Reviewing and evaluating AI-generated implementations.
- Understanding the functionality and design decisions within the project.
- Testing features and investigating bugs.
- Debugging issues and making necessary corrections.
- Reviewing dependencies and their integration.
- Maintaining the project and addressing reported issues.

AI-generated code is not automatically correct, secure, or maintainable. It still requires engineering judgment, testing, review, and ongoing maintenance.

The source code is publicly available, and everyone is welcome to inspect it, question implementation decisions, report problems, and contribute improvements.

**I'm not claiming every line was manually typed by me. I'm claiming responsibility for the software I choose to publish and maintain.**

## Like this project?

 Please consider leaving a tip on Ko-Fi :)

 <p align="center"><a href='https://ko-fi.com/aneeskhan47' target='_blank'><img height='42' style='border:0px;height:42px;' src='https://cdn.ko-fi.com/cdn/kofi3.png?v=3' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a></p>
  
*No bloat. No telemetry. Just stats.*
