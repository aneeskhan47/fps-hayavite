#include "core/version_util.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <cwctype>

void StripPathFromDisplayIcon(const char* raw, char* out, size_t cap)
{
    if (!cap) return;
    out[0] = '\0';
    if (!raw || !raw[0]) return;
    const char* p = raw;
    if (*p == '"') {
        ++p;
        const char* q = strchr(p, '"');
        if (q) {
            size_t n = (size_t)(q - p);
            if (n >= cap) n = cap - 1;
            memcpy(out, p, n);
            out[n] = '\0';
        }
        return;
    }
    const char* comma = strchr(p, ',');
    size_t n = comma ? (size_t)(comma - p) : strlen(p);
    while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\t')) n--;
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n);
    out[n] = '\0';
}

void ExtractFirstQuotedPath(const char* raw, char* out, size_t cap)
{
    if (!cap) return;
    out[0] = '\0';
    if (!raw || !raw[0]) return;
    while (*raw == ' ' || *raw == '\t') ++raw;
    if (*raw == '"') {
        StripPathFromDisplayIcon(raw, out, cap);
        return;
    }
    const char* sp = raw;
    const char* end = raw;
    while (*end && *end != ' ' && *end != '\t') ++end;
    size_t n = (size_t)(end - sp);
    if (n >= cap) n = cap - 1;
    memcpy(out, sp, n);
    out[n] = '\0';
}

bool ParseDisplayVersionToQuad(const char* s, DWORD* verMS, DWORD* verLS)
{
    if (!s || !verMS || !verLS) return false;
    while (*s == ' ' || *s == '\t') ++s;
    if (*s == 'v' || *s == 'V') ++s;
    int v[4] = {0, 0, 0, 0};
    int n = 0;
    const char* p = s;
    while (n < 4 && *p) {
        char* end = nullptr;
        long x = strtol(p, &end, 10);
        if (end == p) break;
        v[n++] = (int)x;
        p = end;
        if (*p == '.' || *p == ',') ++p;
        else if (*p == '-' || *p == '+') break;
        else if (*p && (*p < '0' || *p > '9')) break;
    }
    if (n == 0) return false;
    WORD maj = (WORD)(n >= 1 ? v[0] : 0);
    WORD minr = (WORD)(n >= 2 ? v[1] : 0);
    WORD pat = (WORD)(n >= 3 ? v[2] : 0);
    WORD bld = (WORD)(n >= 4 ? v[3] : 0);
    *verMS = ((DWORD)maj << 16) | (DWORD)minr;
    *verLS = ((DWORD)pat << 16) | (DWORD)bld;
    return true;
}

int CompareFileVersionQuad(DWORD aMS, DWORD aLS, DWORD bMS, DWORD bLS)
{
    if (aMS != bMS) return (aMS > bMS) ? 1 : -1;
    if (aLS != bLS) return (aLS > bLS) ? 1 : -1;
    return 0;
}

// Win32_OperatingSystem.LastBootUpTime as CIM datetime -> FILETIME (UTC).
// The trailing +/-minutes is the WMI UTC offset; ignoring it made last boot look "newer" than the
// install marker and cleared PawnIORequiresReboot incorrectly on some locales.
bool CimDateTimeStringToFileTimeUtc(const wchar_t* wsz, FILETIME* pft)
{
    if (!wsz || !pft) return false;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (swscanf_s(wsz, L"%4d%2d%2d%2d%2d%2d", &y, &mo, &d, &h, &mi, &s) != 6)
        return false;

    int biasMin = 0;
    const wchar_t* dot = wcschr(wsz, L'.');
    if (dot) {
        const wchar_t* p = dot + 1;
        while (*p && iswdigit(*p)) ++p;
        if (*p == L'+' || *p == L'-')
            biasMin = _wtoi(p);
    } else {
        const wchar_t* q = wsz + 14;
        while (*q && *q != L'+' && *q != L'-') ++q;
        if (*q == L'+' || *q == L'-')
            biasMin = _wtoi(q);
    }

    struct tm t = {};
    t.tm_year = y - 1900;
    t.tm_mon = mo - 1;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = mi;
    t.tm_sec = s;
    time_t tt = _mkgmtime(&t);
    if (tt == (time_t)-1) return false;
    tt -= (time_t)biasMin * 60;

    ULARGE_INTEGER u;
    u.QuadPart = (unsigned long long)(tt + 11644473600LL) * 10000000ULL;
    *pft = *(FILETIME*)&u;
    return true;
}

// bootFt and markerFt must be comparable (same epoch). minSlack100ns avoids borderline ties.
bool LastBootUtcPlausiblyAfterPawnIOInstall(const FILETIME* bootFt, const FILETIME* markerFt,
                                                   ULONGLONG minSlack100ns)
{
    ULARGE_INTEGER b, m;
    b.LowPart = bootFt->dwLowDateTime;
    b.HighPart = bootFt->dwHighDateTime;
    m.LowPart = markerFt->dwLowDateTime;
    m.HighPart = markerFt->dwHighDateTime;
    if (b.QuadPart <= m.QuadPart)
        return false;
    return (b.QuadPart - m.QuadPart) >= minSlack100ns;
}

bool ExtractJsonStringField(const std::string& json, const char* key, std::string& out)
{
    const std::string quotedKey = std::string("\"") + key + "\"";
    size_t pos = json.find(quotedKey);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + quotedKey.size());
    if (pos == std::string::npos) return false;
    const size_t start = json.find('"', pos + 1);
    if (start == std::string::npos) return false;
    const size_t end = json.find('"', start + 1);
    if (end == std::string::npos) return false;
    out = json.substr(start + 1, end - start - 1);
    return true;
}

bool IsNewerVersion(const char* candidate, const char* current)
{
    DWORD cMS = 0, cLS = 0, curMS = 0, curLS = 0;
    if (!ParseDisplayVersionToQuad(candidate, &cMS, &cLS)) return false;
    if (!ParseDisplayVersionToQuad(current, &curMS, &curLS)) return false;
    return CompareFileVersionQuad(cMS, cLS, curMS, curLS) > 0;
}