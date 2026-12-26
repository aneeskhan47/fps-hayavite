#include "core/startup_task_xml.h"

static std::wstring XmlEscape(const std::wstring& s)
{
    std::wstring out;
    for (wchar_t c : s) {
        switch (c) {
        case L'&': out += L"&amp;"; break;
        case L'<': out += L"&lt;"; break;
        case L'>': out += L"&gt;"; break;
        default:   out += c;
        }
    }
    return out;
}

std::wstring BuildStartupTaskXml(const std::wstring& userSid, const std::wstring& exePath)
{
    const std::wstring user = XmlEscape(userSid);
    const size_t slash = exePath.find_last_of(L'\\');
    const std::wstring dir = XmlEscape(slash == std::wstring::npos ? L"" : exePath.substr(0, slash));

    // HighestAvailable: the app needs administrator rights, and a task may start it elevated
    // without a UAC prompt at every sign-in (the Startup folder and the Run key cannot).
    // The scheduler's defaults would not start it on battery, stop it after 3 days, and run it
    // at below-normal priority (7).
    return
        L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        L"<RegistrationInfo><Description>Starts FPS Hayavite when you sign in.</Description></RegistrationInfo>"
        L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + user + L"</UserId><Delay>PT5S</Delay></LogonTrigger></Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>" + user + L"</UserId>"
        L"<LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
        L"<Settings>"
        L"<MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
        L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
        L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
        L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>"
        L"<Priority>5</Priority>"
        L"</Settings>"
        L"<Actions Context=\"Author\"><Exec><Command>" + XmlEscape(exePath) + L"</Command>"
        L"<Arguments>" + std::wstring(L"" STARTUP_SWITCH) + L"</Arguments>"
        L"<WorkingDirectory>" + dir + L"</WorkingDirectory></Exec></Actions>"
        L"</Task>";
}
