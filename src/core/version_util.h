// String / version / time parsing used by the PawnIO installer checks and the update checker.
#pragma once

#include <windows.h>
#include <cstddef>
#include <string>

// Registry DisplayIcon value ("\"C:\\x.exe\",0" or "C:\\x.exe,0") -> executable path.
void StripPathFromDisplayIcon(const char* raw, char* out, size_t cap);

// First (optionally quoted) path of a command line such as an UninstallString.
void ExtractFirstQuotedPath(const char* raw, char* out, size_t cap);

// "1.2.3.4", "v2.0", "1,2,3" -> file-version quad (MS = major.minor, LS = patch.build).
bool ParseDisplayVersionToQuad(const char* s, DWORD* verMS, DWORD* verLS);

// -1 / 0 / 1 comparison of two version quads.
int CompareFileVersionQuad(DWORD aMS, DWORD aLS, DWORD bMS, DWORD bLS);

// WMI CIM datetime ("yyyymmddHHMMSS.mmmmmm+UUU") -> UTC FILETIME, honouring the UTC offset.
bool CimDateTimeStringToFileTimeUtc(const wchar_t* wsz, FILETIME* pft);

// True if bootFt is later than markerFt by at least minSlack100ns.
bool LastBootUtcPlausiblyAfterPawnIOInstall(const FILETIME* bootFt, const FILETIME* markerFt,
                                            ULONGLONG minSlack100ns);

// Value of a top-level string field in a JSON document (simple search, no escapes),
// e.g. "tag_name" of a GitHub release. Returns false if the field is missing.
bool ExtractJsonStringField(const std::string& json, const char* key, std::string& out);
