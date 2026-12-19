#include "app/pawnio.h"

#include "app/app.h"
#include "config/config.h"
#include "core/version_util.h"
#include "locale/locale.h"

#include <windows.h>
#include <shellapi.h>
#include <wbemidl.h>
#include <comdef.h>
#include <cstdio>
#include <cstring>
#include <vector>

// ═══════════════════════════════════════════════════════════════════════════
// PawnIO Driver Installation — required for LibreHardwareMonitor
// ═══════════════════════════════════════════════════════════════════════════
static HKEY OpenPawnIOUninstallKeyRead()
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExA(
            HKEY_LOCAL_MACHINE,
            "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PawnIO",
            0, KEY_READ, &hKey) == ERROR_SUCCESS)
        return hKey;
    if (RegOpenKeyExA(
            HKEY_LOCAL_MACHINE,
            "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PawnIO",
            0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS)
        return hKey;
    return nullptr;
}

static bool RegQuerySzA(HKEY hKey, const char* valueName, char* buf, DWORD cap)
{
    if (!cap) return false;
    DWORD sz = cap;
    DWORD typ = 0;
    if (RegQueryValueExA(hKey, valueName, nullptr, &typ,
                         reinterpret_cast<LPBYTE>(buf), &sz) != ERROR_SUCCESS)
        return false;
    if (typ != REG_SZ && typ != REG_EXPAND_SZ)
        return false;
    buf[cap - 1] = '\0';
    return buf[0] != '\0';
}

// Check if PawnIO driver is installed via registry
// LibreHardwareMonitor checks: SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO
static bool IsPawnIOInstalled()
{
    HKEY hKey = OpenPawnIOUninstallKeyRead();
    if (!hKey)
        return false;
    char versionStr[64] = {0};
    bool ok = RegQuerySzA(hKey, "DisplayVersion", versionStr, sizeof(versionStr));
    RegCloseKey(hKey);
    return ok;
}

static bool GetFileVersionQuad(const char* path, DWORD* verMS, DWORD* verLS)
{
    if (!path || !path[0] || !verMS || !verLS)
        return false;
    DWORD dummy = 0;
    DWORD verSize = GetFileVersionInfoSizeA(path, &dummy);
    if (!verSize)
        return false;
    std::vector<BYTE> data(verSize);
    if (!GetFileVersionInfoA(path, 0, verSize, data.data()))
        return false;
    VS_FIXEDFILEINFO* ffi = nullptr;
    UINT ffiLen = 0;
    if (!VerQueryValueA(data.data(), "\\", reinterpret_cast<void**>(&ffi), &ffiLen) || !ffi ||
        ffiLen < sizeof(VS_FIXEDFILEINFO))
        return false;
    *verMS = ffi->dwFileVersionMS;
    *verLS = ffi->dwFileVersionLS;
    return (*verMS | *verLS) != 0;
}

// Write embedded PawnIO_setup.exe bytes to an absolute path (overwrites).
static bool WriteEmbeddedPawnIOSetupToPath(const char* destPath)
{
    HMODULE hModule = GetModuleHandle(nullptr);
    HRSRC hResource = FindResource(hModule, MAKEINTRESOURCE(IDR_PAWNIO_SETUP), RT_RCDATA);
    if (!hResource)
        return false;
    HGLOBAL hLoadedResource = LoadResource(hModule, hResource);
    if (!hLoadedResource)
        return false;
    LPVOID pResourceData = LockResource(hLoadedResource);
    DWORD dwResourceSize = SizeofResource(hModule, hResource);
    if (!pResourceData || dwResourceSize == 0)
        return false;
    HANDLE hFile = CreateFileA(destPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return false;
    DWORD bytesWritten = 0;
    BOOL writeResult = WriteFile(hFile, pResourceData, dwResourceSize, &bytesWritten, nullptr);
    CloseHandle(hFile);
    if (!writeResult || bytesWritten != dwResourceSize) {
        DeleteFileA(destPath);
        return false;
    }
    return true;
}

static bool GetBundledPawnIOSetupVersion(DWORD* verMS, DWORD* verLS)
{
    char tempPath[MAX_PATH];
    char tempFile[MAX_PATH];
    if (GetTempPathA(MAX_PATH, tempPath) == 0)
        return false;
    snprintf(tempFile, MAX_PATH, "%sFPSHayavite_PawnIO_setup_%llu.exe", tempPath,
             (unsigned long long)GetTickCount64());
    if (!WriteEmbeddedPawnIOSetupToPath(tempFile))
        return false;
    bool ok = GetFileVersionQuad(tempFile, verMS, verLS);
    DeleteFileA(tempFile);
    return ok;
}


static bool PathFileExistsA_(const char* p)
{
    return p && p[0] && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

static bool TryJoinExe(char* out, size_t cap, const char* dir, const char* exeName)
{
    if (!dir || !dir[0]) return false;
    size_t len = strlen(dir);
    while (len > 0 && (dir[len - 1] == '\\' || dir[len - 1] == '/')) len--;
    int n = snprintf(out, cap, "%.*s\\%s", (int)len, dir, exeName);
    return n > 0 && (size_t)n < cap && PathFileExistsA_(out);
}


// Installed version: prefer file version from uninstall-related paths, else DisplayVersion string.
static bool GetInstalledPawnIOVersionQuad(DWORD* verMS, DWORD* verLS)
{
    if (!verMS || !verLS) return false;
    *verMS = *verLS = 0;
    HKEY hKey = OpenPawnIOUninstallKeyRead();
    if (!hKey)
        return false;

    char buf512[512];
    char path[MAX_PATH];

    auto tryPath = [&](const char* candidate) -> bool {
        if (!candidate || !candidate[0]) return false;
        if (!PathFileExistsA_(candidate)) return false;
        return GetFileVersionQuad(candidate, verMS, verLS);
    };

    bool got = false;
    if (RegQuerySzA(hKey, "DisplayIcon", buf512, sizeof(buf512))) {
        StripPathFromDisplayIcon(buf512, path, sizeof(path));
        got = tryPath(path);
    }
    if (!got) {
        DWORD typ = 0;
        DWORD sz = sizeof(buf512);
        if (RegQueryValueExA(hKey, "InstallLocation", nullptr, &typ,
                             reinterpret_cast<LPBYTE>(buf512), &sz) == ERROR_SUCCESS &&
            (typ == REG_SZ || typ == REG_EXPAND_SZ) && buf512[0]) {
            buf512[sizeof(buf512) - 1] = '\0';
            if (typ == REG_EXPAND_SZ) {
                char expanded[512];
                if (ExpandEnvironmentStringsA(buf512, expanded, sizeof(expanded)) > 1)
                    snprintf(buf512, sizeof(buf512), "%s", expanded);
            }
            if (TryJoinExe(path, sizeof(path), buf512, "PawnIO.exe") && tryPath(path)) got = true;
            if (!got && TryJoinExe(path, sizeof(path), buf512, "PawnIO_setup.exe") && tryPath(path)) got = true;
        }
    }
    if (!got && RegQuerySzA(hKey, "UninstallString", buf512, sizeof(buf512))) {
        ExtractFirstQuotedPath(buf512, path, sizeof(path));
        if (!got && tryPath(path)) got = true;
    }
    if (!got)
        got = tryPath("C:\\Windows\\System32\\drivers\\PawnIO.sys");

    char disp[64] = {0};
    if (!got && RegQuerySzA(hKey, "DisplayVersion", disp, sizeof(disp)))
        got = ParseDisplayVersionToQuad(disp, verMS, verLS);

    RegCloseKey(hKey);
    return got && (*verMS != 0 || *verLS != 0);
}


static bool WmiQueryLastBootUtcFileTime(FILETIME* pft)
{
    if (!pft) return false;
    pft->dwLowDateTime = pft->dwHighDateTime = 0;
    HRESULT hrInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool comNeedsUninit = SUCCEEDED(hrInit);
    if (FAILED(hrInit) && hrInit != RPC_E_CHANGED_MODE)
        return false;

    IWbemLocator* pLoc = nullptr;
    IWbemServices* pSvc = nullptr;
    IEnumWbemClassObject* pEnum = nullptr;
    IWbemClassObject* pObj = nullptr;
    VARIANT vt;
    VariantInit(&vt);
    ULONG ret = 0;
    bool ok = false;

    HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
                                  reinterpret_cast<void**>(&pLoc));
    if (FAILED(hr) || !pLoc) goto wmi_cleanup;

    hr = pLoc->ConnectServer(_bstr_t(L"ROOT\\CIMV2"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &pSvc);
    if (FAILED(hr) || !pSvc) goto wmi_cleanup;

    hr = CoSetProxyBlanket(pSvc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                           RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    if (FAILED(hr)) goto wmi_cleanup;

    hr = pSvc->ExecQuery(_bstr_t(L"WQL"), _bstr_t(L"SELECT LastBootUpTime FROM Win32_OperatingSystem"),
                         WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &pEnum);
    if (FAILED(hr) || !pEnum) goto wmi_cleanup;

    if (pEnum->Next(WBEM_INFINITE, 1, &pObj, &ret) != S_OK || !pObj) goto wmi_cleanup;

    hr = pObj->Get(L"LastBootUpTime", 0, &vt, nullptr, nullptr);
    if (FAILED(hr)) goto wmi_cleanup;
    if (vt.vt == VT_BSTR && vt.bstrVal)
        ok = CimDateTimeStringToFileTimeUtc(vt.bstrVal, pft);

wmi_cleanup:
    VariantClear(&vt);
    if (pObj) pObj->Release();
    if (pEnum) pEnum->Release();
    if (pSvc) pSvc->Release();
    if (pLoc) pLoc->Release();
    if (comNeedsUninit) CoUninitialize();
    return ok;
}

static bool CommitPawnIORebootPendingToIni()
{
    InitConfigPath();
    FILETIME ft = {};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    char hex[20];
    snprintf(hex, sizeof(hex), "%016llX", (unsigned long long)u.QuadPart);

    for (int attempt = 0; attempt < 12; attempt++) {
        if (!WritePawnIORebootPendingStateFile(hex)) {
            Sleep(30);
            continue;
        }
        WriteIniStr("App", "PawnIOInstallUtcHex", hex);
        WriteIniInt("App", "PawnIORequiresReboot", 1);

        char verifyFile[48] = {};
        const bool fileOk =
            ReadPawnIORebootPendingStateFile(verifyFile, sizeof(verifyFile)) && (_stricmp(verifyFile, hex) == 0);
        if (!fileOk) {
            Sleep(30);
            continue;
        }

        if (ReadIniInt("App", "PawnIORequiresReboot", 0) == 0) {
            WriteIniStr("App", "PawnIOInstallUtcHex", hex);
            WriteIniInt("App", "PawnIORequiresReboot", 1);
        }
        char verify[40] = {};
        ReadIniStr("App", "PawnIOInstallUtcHex", verify, sizeof(verify));
        if (_stricmp(verify, hex) != 0) {
            WriteIniStr("App", "PawnIOInstallUtcHex", hex);
            WriteIniInt("App", "PawnIORequiresReboot", 1);
            ReadIniStr("App", "PawnIOInstallUtcHex", verify, sizeof(verify));
        }
        if (ReadIniInt("App", "PawnIORequiresReboot", 0) != 0 && _stricmp(verify, hex) == 0)
            return true;

        // Sidecar is authoritative; INI can be flaky with some tools.
        if (fileOk)
            return true;

        Sleep(30);
    }
    return false;
}

static void ClearPawnIORebootPendingAll()
{
    InitConfigPath();
    WriteIniInt("App", "PawnIORequiresReboot", 0);
    WriteIniStr("App", "PawnIOInstallUtcHex", "");
    DeletePawnIORebootPendingStateFile();
}

// Approximate last boot in the same UTC FILETIME domain as GetSystemTimeAsFileTime (install marker).
// Avoids WMI/CIM timezone mismatches that kept the reboot gate latched after a real restart.
static bool ApproxLastBootFromUptimeFileTime(FILETIME* pft)
{
    if (!pft) return false;
    FILETIME nowFt = {};
    GetSystemTimeAsFileTime(&nowFt);
    ULARGE_INTEGER now;
    now.LowPart = nowFt.dwLowDateTime;
    now.HighPart = nowFt.dwHighDateTime;
    const ULONGLONG uptime100ns = GetTickCount64() * 10000ULL;
    if (uptime100ns == 0 || now.QuadPart <= uptime100ns)
        return false;
    ULARGE_INTEGER boot;
    boot.QuadPart = now.QuadPart - uptime100ns;
    pft->dwLowDateTime = boot.LowPart;
    pft->dwHighDateTime = boot.HighPart;
    return true;
}


static bool ReadPawnIOInstallMarkerFileTime(FILETIME* pft)
{
    if (!pft) return false;
    char hex[32] = {};
    ReadIniStr("App", "PawnIOInstallUtcHex", hex, sizeof(hex));
    if (strlen(hex) != 16) return false;
    unsigned long long v = 0;
    if (sscanf_s(hex, "%llx", &v) != 1) return false;
    ULARGE_INTEGER u;
    u.QuadPart = v;
    pft->dwLowDateTime = u.LowPart;
    pft->dwHighDateTime = u.HighPart;
    return true;
}

static bool AcquireShutdownPrivilege()
{
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken))
        return false;
    TOKEN_PRIVILEGES tkp = {};
    tkp.PrivilegeCount = 1;
    tkp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (!LookupPrivilegeValueA(nullptr, "SeShutdownPrivilege", &tkp.Privileges[0].Luid)) {
        CloseHandle(hToken);
        return false;
    }
    BOOL ok = AdjustTokenPrivileges(hToken, FALSE, &tkp, 0, nullptr, nullptr);
    CloseHandle(hToken);
    return ok != FALSE;
}

// Same restart choice whenever a reboot is required (post-install / gate / WMI / bad marker).
// MB_SYSTEMMODAL + topmost + foreground so it is not lost behind other windows.
static void ForceShowPawnIORestartRequiredDialogThenExit(const char* situationLeadId,
                                                         const char* situationLeadEn)
{
    const UINT kMb =
        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND | MB_SYSTEMMODAL;

    const std::wstring lead = locale::ToWide(locale::DialogBody(situationLeadId, situationLeadEn));
    const std::wstring tail = locale::ToWide(locale::DialogBody(
        "restart_required",
        "Important: save your work in other apps before restarting. Unsaved data may be lost.\n\n"
        "A full system restart is required before FPS Hayavite can run.\n\n"
        "Yes \xE2\x80\x94 restart this PC now (FPS Hayavite will close first)\n"
        "No \xE2\x80\x94 restart later (FPS Hayavite will close; use Start \xE2\x86\x92 Power \xE2\x86\x92 Restart when ready)\n\n"));

    wchar_t body[2048];
    _snwprintf_s(body, _TRUNCATE, L"%s\n\n%s", lead.c_str(), tail.c_str());

    const int r = MessageBoxW(
        nullptr, body,
        locale::ToWide(locale::DialogTitle("restart_required", "FPS Hayavite \xE2\x80\x94 Restart required")).c_str(),
        kMb);

    if (r == IDYES) {
        if (AcquireShutdownPrivilege()) {
            ExitWindowsEx(EWX_REBOOT | EWX_FORCEIFHUNG,
                          SHTDN_REASON_MAJOR_APPLICATION | SHTDN_REASON_MINOR_INSTALLATION |
                              SHTDN_REASON_FLAG_PLANNED);
        }
        MessageBoxW(nullptr,
                    locale::ToWide(locale::DialogBody(
                        "restart_failed",
                        "Could not start an automatic restart. Please restart your PC manually "
                        "(Start \xE2\x86\x92 Power \xE2\x86\x92 Restart), then start FPS Hayavite again.")).c_str(),
                    locale::ToWide(locale::DialogTitle("restart_failed", "FPS Hayavite")).c_str(),
                    MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND | MB_SYSTEMMODAL);
    }
    ExitProcess(0);
}

// Block startup until Windows has rebooted since the last PawnIO install/update (config.ini [App] + sidecar state).
static void CheckPawnIORebootGateOrExit()
{
    InitConfigPath();

    char hex[48] = {};
    ReadIniStr("App", "PawnIOInstallUtcHex", hex, sizeof(hex));
    char fileHex[48] = {};
    const bool fileOk = ReadPawnIORebootPendingStateFile(fileHex, sizeof(fileHex));
    int rb = ReadIniInt("App", "PawnIORequiresReboot", 0);

    if (fileOk) {
        if (rb == 0 || _stricmp(hex, fileHex) != 0 || strlen(hex) != 16) {
            WriteIniStr("App", "PawnIOInstallUtcHex", fileHex);
            WriteIniInt("App", "PawnIORequiresReboot", 1);
        }
        snprintf(hex, sizeof(hex), "%s", fileHex);
        rb = 1;
    }

    if (rb == 0)
        return;

    FILETIME marker = {};
    if (!ReadPawnIOInstallMarkerFileTime(&marker)) {
        ForceShowPawnIORestartRequiredDialogThenExit(
            "restart_marker_invalid",
            "FPS Hayavite is waiting for a system restart after PawnIO was installed or updated, "
            "but the restart marker in config.ini is missing or invalid.\n\n"
            "If this persists after restarting Windows, delete PawnIORequiresReboot and "
            "PawnIOInstallUtcHex under [App] in config.ini and delete fpsoverlay-pawnio-reboot.state "
            "next to FPSHayavite.exe.");
        return;
    }

    FILETIME bootApprox = {};
    const bool haveBootApprox = ApproxLastBootFromUptimeFileTime(&bootApprox);
    if (haveBootApprox && LastBootUtcPlausiblyAfterPawnIOInstall(&bootApprox, &marker, 3ULL * 10000000ULL)) {
        ClearPawnIORebootPendingAll();
        return;
    }

    FILETIME bootWmi = {};
    const bool haveBootWmi = WmiQueryLastBootUtcFileTime(&bootWmi);
    if (haveBootWmi && LastBootUtcPlausiblyAfterPawnIOInstall(&bootWmi, &marker, 45ULL * 10000000ULL)) {
        ClearPawnIORebootPendingAll();
        return;
    }

    if (!haveBootApprox && !haveBootWmi) {
        ForceShowPawnIORestartRequiredDialogThenExit(
            "cannot_verify_boot",
            "FPS Hayavite cannot verify that this PC has restarted since PawnIO was installed or updated "
            "(Windows could not report the last boot time). A full restart is still required.");
        return;
    }

    ForceShowPawnIORestartRequiredDialogThenExit(
        "must_restart_windows",
        "You must restart Windows before using FPS Hayavite.\n\n"
        "PawnIO was installed or updated earlier, and this session has not completed a full system restart yet.");
}

// Called after PawnIO_setup exits 0 and reboot pending is already committed to config.ini.
static void RequireSystemRestartAfterPawnIOSetup()
{
    ForceShowPawnIORestartRequiredDialogThenExit(
        "pawnio_installed_success",
        "PawnIO was installed or updated successfully.");
}

// Extract embedded PawnIO_setup.exe and run it (-install). Success only if the process exits with code 0.
static bool ExtractAndRunPawnIOSetup()
{
    char tempPath[MAX_PATH];
    char tempFile[MAX_PATH];
    if (GetTempPathA(MAX_PATH, tempPath) == 0)
        return false;
    snprintf(tempFile, MAX_PATH, "%sFPSHayavite_PawnIO_setup_run_%llu.exe", tempPath,
             (unsigned long long)GetTickCount64());
    if (!WriteEmbeddedPawnIOSetupToPath(tempFile))
        return false;

    SHELLEXECUTEINFOA sei = { sizeof(sei) };
    sei.lpVerb = "runas";
    sei.lpFile = tempFile;
    sei.lpParameters = "-install";
    sei.nShow = SW_HIDE;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;

    if (!ShellExecuteExA(&sei)) {
        DeleteFileA(tempFile);
        return false;
    }

    if (!sei.hProcess) {
        DeleteFileA(tempFile);
        return false;
    }

    WaitForSingleObject(sei.hProcess, INFINITE);
    DWORD exitCode = (DWORD)-1;
    if (!GetExitCodeProcess(sei.hProcess, &exitCode)) {
        CloseHandle(sei.hProcess);
        DeleteFileA(tempFile);
        return false;
    }
    CloseHandle(sei.hProcess);
    DeleteFileA(tempFile);

    if (exitCode == STILL_ACTIVE)
        return false;
    return exitCode == 0;
}

// True if bundled PawnIO_setup.exe is newer than the installed build (skip if we cannot read bundled version).
static bool IsPawnIOOutdatedVsBundled()
{
    DWORD bundledMS = 0, bundledLS = 0;
    if (!GetBundledPawnIOSetupVersion(&bundledMS, &bundledLS))
        return false;
    DWORD installedMS = 0, installedLS = 0;
    if (!GetInstalledPawnIOVersionQuad(&installedMS, &installedLS))
        return false;
    return CompareFileVersionQuad(installedMS, installedLS, bundledMS, bundledLS) < 0;
}

// Block until PawnIO is present and at least as new as the bundled installer, or exit the app.
void EnforcePawnIOOrExit()
{
    CheckPawnIORebootGateOrExit();

    for (;;) {
        if (!IsPawnIOInstalled()) {
            int r = MessageBoxW(
                nullptr,
                locale::ToWide(locale::DialogBody(
                    "pawnio_required",
                    "The PawnIO driver is required for FPS Hayavite.\n\n"
                    "LibreHardwareMonitor uses it for CPU and GPU temperatures. "
                    "The app cannot continue without it.\n\n"
                    "Click OK to install PawnIO.\n"
                    "Click Cancel to exit.")).c_str(),
                locale::ToWide(locale::DialogTitle(
                    "pawnio_required", "FPS Hayavite \xE2\x80\x94 PawnIO required")).c_str(),
                MB_OKCANCEL | MB_ICONWARNING | MB_TOPMOST);
            if (r != IDOK)
                ExitProcess(1);
            if (!ExtractAndRunPawnIOSetup()) {
                MessageBoxW(nullptr,
                    locale::ToWide(locale::DialogBody(
                        "pawnio_install_failed",
                        "PawnIO setup did not finish successfully. The installer exited with an error "
                        "(for example, an existing PawnIO build must be removed first).\n\n"
                        "Uninstall PawnIO from Windows Settings \xE2\x86\x92 Apps \xE2\x86\x92 Installed apps, "
                        "then click OK again here.")).c_str(),
                    locale::ToWide(locale::DialogTitle("pawnio_install_failed", "FPS Hayavite")).c_str(),
                    MB_OK | MB_ICONERROR | MB_TOPMOST);
                continue;
            }
            if (!CommitPawnIORebootPendingToIni()) {
                MessageBoxW(nullptr,
                    locale::ToWide(locale::DialogBody(
                        "pawnio_save_restart_failed_install",
                        "FPS Hayavite could not save the restart requirement (config.ini or "
                        "fpsoverlay-pawnio-reboot.state next to FPSHayavite.exe). Check the folder is writable, "
                        "then try installing PawnIO again.")).c_str(),
                    locale::ToWide(locale::DialogTitle("pawnio_save_restart_failed_install", "FPS Hayavite")).c_str(),
                    MB_OK | MB_ICONERROR | MB_TOPMOST);
                ExitProcess(1);
            }
            RequireSystemRestartAfterPawnIOSetup();
        }

        if (IsPawnIOOutdatedVsBundled()) {
            int r = MessageBoxW(
                nullptr,
                locale::ToWide(locale::DialogBody(
                    "pawnio_outdated",
                    "Your PawnIO driver is older than the version bundled with FPS Hayavite.\n\n"
                    "An outdated PawnIO can break LibreHardwareMonitor (missing or wrong temperatures). "
                    "You must update to continue.\n\n"
                    "Click OK to update now (replaces the existing install).\n"
                    "Click Cancel to exit.")).c_str(),
                locale::ToWide(locale::DialogTitle(
                    "pawnio_outdated", "FPS Hayavite \xE2\x80\x94 PawnIO update required")).c_str(),
                MB_OKCANCEL | MB_ICONWARNING | MB_TOPMOST);
            if (r != IDOK)
                ExitProcess(1);
            if (!ExtractAndRunPawnIOSetup()) {
                MessageBoxW(nullptr,
                    locale::ToWide(locale::DialogBody(
                        "pawnio_update_failed",
                        "PawnIO update did not finish successfully. The installer exited with an error "
                        "(for example, the old version must be removed before installing again).\n\n"
                        "Uninstall PawnIO from Windows Settings \xE2\x86\x92 Apps \xE2\x86\x92 Installed apps, "
                        "then click OK again here.")).c_str(),
                    locale::ToWide(locale::DialogTitle("pawnio_update_failed", "FPS Hayavite")).c_str(),
                    MB_OK | MB_ICONERROR | MB_TOPMOST);
                continue;
            }
            if (!CommitPawnIORebootPendingToIni()) {
                MessageBoxW(nullptr,
                    locale::ToWide(locale::DialogBody(
                        "pawnio_save_restart_failed_update",
                        "FPS Hayavite could not save the restart requirement (config.ini or "
                        "fpsoverlay-pawnio-reboot.state next to FPSHayavite.exe). Check the folder is writable, "
                        "then try updating PawnIO again.")).c_str(),
                    locale::ToWide(locale::DialogTitle("pawnio_save_restart_failed_update", "FPS Hayavite")).c_str(),
                    MB_OK | MB_ICONERROR | MB_TOPMOST);
                ExitProcess(1);
            }
            RequireSystemRestartAfterPawnIOSetup();
        }
        break;
    }
}
