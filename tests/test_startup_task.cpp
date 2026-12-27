#include "test_framework.h"

#include "core/startup_task_xml.h"

static bool Has(const std::wstring& s, const wchar_t* part) { return s.find(part) != std::wstring::npos; }

TEST_CASE(StartupTask_StartsTheExeElevatedAtSignIn)
{
    const std::wstring x = BuildStartupTaskXml(L"S-1-5-21-1-2-3-1001", L"C:\\Tools\\FPS\\FPSHayavite.exe");
    CHECK(Has(x, L"<LogonTrigger><Enabled>true</Enabled><UserId>S-1-5-21-1-2-3-1001</UserId>"));
    CHECK(Has(x, L"<RunLevel>HighestAvailable</RunLevel>"));
    CHECK(Has(x, L"<Command>C:\\Tools\\FPS\\FPSHayavite.exe</Command>"));
    CHECK(Has(x, L"<Arguments>--startup</Arguments>"));
    CHECK(Has(x, L"<WorkingDirectory>C:\\Tools\\FPS</WorkingDirectory>"));
}

TEST_CASE(StartupTask_RunsOnBatteryWithoutTimeLimit)
{
    const std::wstring x = BuildStartupTaskXml(L"S-1-5-18", L"C:\\a.exe");
    CHECK(Has(x, L"<DisallowStartIfOnBatteries>false<"));
    CHECK(Has(x, L"<StopIfGoingOnBatteries>false<"));
    CHECK(Has(x, L"<ExecutionTimeLimit>PT0S<"));
}

TEST_CASE(StartupTask_EscapesThePath)
{
    const std::wstring x = BuildStartupTaskXml(L"S-1-5-18", L"D:\\Games & <Tools>\\FPSHayavite.exe");
    CHECK(Has(x, L"<Command>D:\\Games &amp; &lt;Tools&gt;\\FPSHayavite.exe</Command>"));
    CHECK(Has(x, L"<WorkingDirectory>D:\\Games &amp; &lt;Tools&gt;</WorkingDirectory>"));
}
