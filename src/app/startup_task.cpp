#include "app/startup_task.h"

#include "core/startup_task_xml.h"

#include <windows.h>
#include <sddl.h>
#include <taskschd.h>
#include <comdef.h>
#include <wrl/client.h>

#include <string>
#include <vector>

#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "comsuppw.lib")

using Microsoft::WRL::ComPtr;

static const wchar_t kTaskName[] = L"FPS Hayavite";

namespace {
struct ComScope {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // fine when already initialised
    ~ComScope() { if (SUCCEEDED(hr)) CoUninitialize(); }
};
}

static ComPtr<ITaskFolder> OpenRootFolder(ComPtr<ITaskService>& service)
{
    ComPtr<ITaskFolder> folder;
    if (FAILED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&service))) ||
        FAILED(service->Connect(_variant_t(), _variant_t(), _variant_t(), _variant_t())) ||
        FAILED(service->GetFolder(_bstr_t(L"\\"), &folder)))
        return nullptr;
    return folder;
}

static std::wstring ExePath()
{
    std::vector<wchar_t> buf(32768);
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
    return n > 0 && n < buf.size() ? std::wstring(buf.data(), n) : std::wstring();
}

static std::wstring CurrentUserSid()
{
    std::wstring out;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return out;
    BYTE buf[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD size = 0;
    LPWSTR sid = nullptr;
    if (GetTokenInformation(token, TokenUser, buf, sizeof(buf), &size) &&
        ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf)->User.Sid, &sid)) {
        out = sid;
        LocalFree(sid);
    }
    CloseHandle(token);
    return out;
}

bool IsStartWithWindowsEnabled()
{
    ComScope com;
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> folder = OpenRootFolder(service);
    ComPtr<IRegisteredTask> task;
    if (!folder || FAILED(folder->GetTask(_bstr_t(kTaskName), &task))) return false;

    VARIANT_BOOL enabled = VARIANT_FALSE;
    if (FAILED(task->get_Enabled(&enabled)) || enabled == VARIANT_FALSE) return false;

    ComPtr<ITaskDefinition> def;
    ComPtr<IActionCollection> actions;
    ComPtr<IAction> action;
    ComPtr<IExecAction> exec;
    _bstr_t path;
    if (FAILED(task->get_Definition(&def)) || FAILED(def->get_Actions(&actions)) ||
        FAILED(actions->get_Item(1, &action)) || FAILED(action.As(&exec)) ||
        FAILED(exec->get_Path(path.GetAddress())) || path.length() == 0)
        return false;
    return CompareStringOrdinal(path, -1, ExePath().c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool SetStartWithWindows(bool enable)
{
    ComScope com;
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> folder = OpenRootFolder(service);
    if (!folder) return false;

    if (!enable) {
        const HRESULT hr = folder->DeleteTask(_bstr_t(kTaskName), 0);
        return SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    }

    const std::wstring exe = ExePath(), sid = CurrentUserSid();
    if (exe.empty() || sid.empty()) return false;
    ComPtr<IRegisteredTask> task;
    return SUCCEEDED(folder->RegisterTask(
        _bstr_t(kTaskName), _bstr_t(BuildStartupTaskXml(sid, exe).c_str()), TASK_CREATE_OR_UPDATE,
        _variant_t(), _variant_t(), TASK_LOGON_INTERACTIVE_TOKEN, _variant_t(), &task));
}
