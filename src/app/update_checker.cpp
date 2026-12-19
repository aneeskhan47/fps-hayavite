#include "app/update_checker.h"

#include "app/app.h"
#include "core/version_util.h"

#include <windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#pragma comment(lib, "winhttp.lib")

std::atomic<bool> g_updateAvailable{false};
std::atomic<bool> g_updateCheckDone{false};
char g_latestVersion[32] = "";

// ═══════════════════════════════════════════════════════════════════════════
// Update checker (checks GitHub releases API)
// ═══════════════════════════════════════════════════════════════════════════
void CheckForUpdatesAsync()
{
    std::thread([]() {
        HINTERNET hSession = WinHttpOpen(L"FPS-Hayavite/2.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) { g_updateCheckDone = true; return; }

        HINTERNET hConnect = WinHttpConnect(hSession, L"api.github.com",
            INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) {
            WinHttpCloseHandle(hSession);
            g_updateCheckDone = true;
            return;
        }

        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET",
            L"/repos/aneeskhan47/fps-overlay/releases/latest",
            nullptr, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);
        if (!hRequest) {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            g_updateCheckDone = true;
            return;
        }

        if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(hRequest, nullptr)) {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            g_updateCheckDone = true;
            return;
        }

        // Read response
        std::string response;
        DWORD bytesRead = 0;
        char buffer[4096];
        while (WinHttpReadData(hRequest, buffer, sizeof(buffer) - 1, &bytesRead) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            response += buffer;
        }

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        // Parse "tag_name" from JSON response (simple string search)
        std::string latestTag;
        if (ExtractJsonStringField(response, "tag_name", latestTag)) {
            snprintf(g_latestVersion, sizeof(g_latestVersion), "%s", latestTag.c_str());

            // Only a higher release counts (a local build ahead of the latest release is not
            // an "update").
            if (IsNewerVersion(g_latestVersion, APP_VERSION))
                g_updateAvailable = true;
        }
        g_updateCheckDone = true;
    }).detach();
}
