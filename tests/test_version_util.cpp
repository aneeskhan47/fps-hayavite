#include "test_framework.h"

#include "core/version_util.h"

static ULONGLONG ToU64(const FILETIME& ft)
{
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return u.QuadPart;
}

static FILETIME FromU64(ULONGLONG v)
{
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)(v & 0xFFFFFFFFull);
    ft.dwHighDateTime = (DWORD)(v >> 32);
    return ft;
}

static ULONGLONG UtcFileTime(WORD y, WORD mo, WORD d, WORD h, WORD mi, WORD s)
{
    SYSTEMTIME st = {};
    st.wYear = y; st.wMonth = mo; st.wDay = d;
    st.wHour = h; st.wMinute = mi; st.wSecond = s;
    FILETIME ft;
    SystemTimeToFileTime(&st, &ft);
    return ToU64(ft);
}

TEST_CASE(ParseDisplayVersionToQuad_ParsesDottedVersions)
{
    DWORD ms = 0, ls = 0;
    CHECK(ParseDisplayVersionToQuad("2.0.1.3", &ms, &ls));
    CHECK_EQ(ms, (DWORD)0x00020000);
    CHECK_EQ(ls, (DWORD)0x00010003);

    CHECK(ParseDisplayVersionToQuad("v1.8", &ms, &ls));
    CHECK_EQ(ms, (DWORD)((1 << 16) | 8));
    CHECK_EQ(ls, (DWORD)0);

    CHECK(ParseDisplayVersionToQuad("1,2,3", &ms, &ls));
    CHECK_EQ(ms, (DWORD)0x00010002);
    CHECK_EQ(ls, (DWORD)0x00030000);

    CHECK(ParseDisplayVersionToQuad("  V3", &ms, &ls));
    CHECK_EQ(ms, (DWORD)(3 << 16));
}

TEST_CASE(ParseDisplayVersionToQuad_StopsAtPreReleaseSuffix)
{
    DWORD ms = 0, ls = 0;
    CHECK(ParseDisplayVersionToQuad("2.0.0-beta.1", &ms, &ls));
    CHECK_EQ(ms, (DWORD)0x00020000);
    CHECK_EQ(ls, (DWORD)0);
}

TEST_CASE(ParseDisplayVersionToQuad_RejectsNonVersions)
{
    DWORD ms = 0, ls = 0;
    CHECK(!ParseDisplayVersionToQuad("", &ms, &ls));
    CHECK(!ParseDisplayVersionToQuad("abc", &ms, &ls));
    CHECK(!ParseDisplayVersionToQuad(nullptr, &ms, &ls));
}

TEST_CASE(CompareFileVersionQuad_OrdersMajorThenPatch)
{
    CHECK_EQ(CompareFileVersionQuad(0x00020000, 0, 0x00010063, 0xFFFF), 1);
    CHECK_EQ(CompareFileVersionQuad(0x00010000, 0x00020000, 0x00010000, 0x00030000), -1);
    CHECK_EQ(CompareFileVersionQuad(0x00010002, 0x00030004, 0x00010002, 0x00030004), 0);
}

TEST_CASE(StripPathFromDisplayIcon_HandlesQuotedAndIndexedPaths)
{
    char out[MAX_PATH];
    StripPathFromDisplayIcon("\"C:\\Program Files\\PawnIO\\PawnIO.exe\",0", out, sizeof(out));
    CHECK_STR(out, "C:\\Program Files\\PawnIO\\PawnIO.exe");
    StripPathFromDisplayIcon("C:\\x\\PawnIO.exe,0", out, sizeof(out));
    CHECK_STR(out, "C:\\x\\PawnIO.exe");
    StripPathFromDisplayIcon("C:\\x\\a.exe  ", out, sizeof(out));
    CHECK_STR(out, "C:\\x\\a.exe");
    StripPathFromDisplayIcon("\"C:\\unterminated", out, sizeof(out));
    CHECK_STR(out, "");
}

TEST_CASE(StripPathFromDisplayIcon_TruncatesToCapacity)
{
    char out[5];
    StripPathFromDisplayIcon("C:\\x\\a.exe", out, sizeof(out));
    CHECK_STR(out, "C:\\x");
}

TEST_CASE(ExtractFirstQuotedPath_TakesExecutableOfCommandLine)
{
    char out[MAX_PATH];
    ExtractFirstQuotedPath("\"C:\\P F\\uninstall.exe\" -uninstall", out, sizeof(out));
    CHECK_STR(out, "C:\\P F\\uninstall.exe");
    ExtractFirstQuotedPath("C:\\x\\uninstall.exe /S", out, sizeof(out));
    CHECK_STR(out, "C:\\x\\uninstall.exe");
    ExtractFirstQuotedPath("   C:\\a.exe", out, sizeof(out));
    CHECK_STR(out, "C:\\a.exe");
}

TEST_CASE(CimDateTime_AppliesUtcOffset)
{
    const ULONGLONG want = UtcFileTime(2024, 1, 1, 0, 0, 0);
    FILETIME ft = {};
    CHECK(CimDateTimeStringToFileTimeUtc(L"20240101000000.000000+000", &ft));
    CHECK_EQ(ToU64(ft), want);
    CHECK(CimDateTimeStringToFileTimeUtc(L"20240101010000.000000+060", &ft));   // UTC+1
    CHECK_EQ(ToU64(ft), want);
    CHECK(CimDateTimeStringToFileTimeUtc(L"20231231190000.000000-300", &ft));   // UTC-5
    CHECK_EQ(ToU64(ft), want);
}

TEST_CASE(CimDateTime_RejectsMalformedInput)
{
    FILETIME ft = {};
    CHECK(!CimDateTimeStringToFileTimeUtc(L"2024", &ft));
    CHECK(!CimDateTimeStringToFileTimeUtc(nullptr, &ft));
}

TEST_CASE(LastBootAfterInstall_RequiresSlack)
{
    const ULONGLONG sec = 10000000ull;
    const FILETIME marker = FromU64(UtcFileTime(2024, 6, 1, 12, 0, 0));
    const FILETIME bootLater = FromU64(ToU64(marker) + 10 * sec);
    const FILETIME bootJustAfter = FromU64(ToU64(marker) + 1 * sec);
    const FILETIME bootBefore = FromU64(ToU64(marker) - 60 * sec);
    CHECK(LastBootUtcPlausiblyAfterPawnIOInstall(&bootLater, &marker, 5 * sec));
    CHECK(!LastBootUtcPlausiblyAfterPawnIOInstall(&bootJustAfter, &marker, 5 * sec));
    CHECK(!LastBootUtcPlausiblyAfterPawnIOInstall(&marker, &marker, 0));
    CHECK(!LastBootUtcPlausiblyAfterPawnIOInstall(&bootBefore, &marker, 0));
}

TEST_CASE(ExtractJsonStringField_ReadsReleaseTag)
{
    std::string tag;
    CHECK(ExtractJsonStringField("{\"url\":\"x\",\"tag_name\": \"v2.1.0\",\"name\":\"y\"}", "tag_name", tag));
    CHECK_STR(tag, "v2.1.0");
    CHECK(ExtractJsonStringField("{\"tag_name\":\"\"}", "tag_name", tag));
    CHECK_STR(tag, "");
    CHECK(!ExtractJsonStringField("{\"message\":\"Not Found\"}", "tag_name", tag));
    CHECK(!ExtractJsonStringField("", "tag_name", tag));
}

TEST_CASE(IsNewerVersion_ComparesNumerically)
{
    CHECK(IsNewerVersion("v2.1.0", "v2.0.0"));
    CHECK(IsNewerVersion("v2.0.10", "v2.0.9"));     // not a string comparison
    CHECK(IsNewerVersion("3.0", "v2.9.9"));
    CHECK(!IsNewerVersion("v1.8.0", "v2.0.0"));     // local build ahead of the latest release
    CHECK(!IsNewerVersion("v2.0.0", "v2.0.0"));
    CHECK(!IsNewerVersion("v2.0", "v2.0.0"));
    CHECK(!IsNewerVersion("nightly", "v2.0.0"));    // unparsable tag: no update
    CHECK(!IsNewerVersion("", "v2.0.0"));
}
