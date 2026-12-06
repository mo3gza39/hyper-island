// flux_shim.h - settings.ini storage + the small logging/settings API the island code calls
// (Wh_Log / Wh_GetIntSetting / Wh_GetStringSetting keep their original names so call sites stay as-is).
// Flux Island is derived from "Hyper Island" 2.6.0 by Tanmay Tiwari (MIT); see LICENSE and CHANGES.md.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <map>
#include <mutex>
#include <string>

namespace flux {

inline constexpr wchar_t kAppName[] = L"FluxIsland";
inline constexpr wchar_t kLegacyDirName[] = L"HyperIslandApp";   // data folder of the previous builds

struct Default { const wchar_t* key; const wchar_t* value; };
// Every settings key with its default (written to a fresh settings.ini on first run).
inline constexpr Default kDefaults[] = {
    {L"Position", L"top-center"},          {L"TargetMonitor", L"0"},
    {L"OffsetX", L"0"},                    {L"OffsetY", L"0"},
    {L"SizeScale", L"1.0"},                {L"AutoDpiScale", L"true"},
    {L"AlwaysOnTop", L"true"},             {L"PillOpacity", L"1.0"},
    {L"Theme", L"auto"},                   {L"BackdropStyle", L"$Liquid TintOpacity=0.34 FocusOpacity=0.55"},
    {L"LiquidGlass", L"true"},             {L"SpringBounce", L"true"},
    {L"SiriGlow", L"true"},
    {L"FocusFullscreen", L"true"},         {L"ClipboardHistory", L"true"},
    {L"AudioFallback", L"true"},           {L"ExpenseCurrency", L""},
    {L"BrightnessEnabled", L"true"},       {L"CaptureVolumeKeys", L"true"},
    {L"NotificationPopups", L"true"},      {L"BluetoothPopups", L"true"},
    {L"WifiPopups", L"true"},              {L"WaterGoal", L"8"},
    {L"WaterReminderMinutes", L"90"},
    {L"FontFamily", L""},
};

struct CiLess {
    bool operator()(const std::wstring& a, const std::wstring& b) const { return _wcsicmp(a.c_str(), b.c_str()) < 0; }
};
using Map = std::map<std::wstring, std::wstring, CiLess>;
inline std::mutex& Mu() { static std::mutex m; return m; }
inline Map& Values() { static Map v; return v; }

inline const std::wstring& DataDir() {            // %LOCALAPPDATA%\FluxIsland
    static const std::wstring dir = [] {
        wchar_t b[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
        if (!n || n >= MAX_PATH) return std::wstring(L".");
        const std::wstring root(b);
        std::wstring d = root + L"\\" + kAppName;
        // First run after the rename: adopt the old HyperIslandApp folder (settings, tasks, notes, ...).
        if (GetFileAttributesW(d.c_str()) == INVALID_FILE_ATTRIBUTES)
            MoveFileExW((root + L"\\" + kLegacyDirName).c_str(), d.c_str(), 0);
        CreateDirectoryW(d.c_str(), nullptr);
        return d;
    }();
    return dir;
}
inline std::wstring DataFile(const wchar_t* name) { return DataDir() + L"\\" + name; }
inline std::wstring SettingsPath() { return DataFile(L"settings.ini"); }

inline std::wstring Trim(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    return s.substr(a, s.find_last_not_of(L" \t\r\n") - a + 1);
}
inline bool ReadUtf8File(const std::wstring& path, std::wstring& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string bytes; char buf[4096]; DWORD n = 0;
    while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n) { bytes.append(buf, n); if (bytes.size() > (1u << 20)) break; }
    CloseHandle(h);
    out.clear();
    if (!bytes.empty()) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
        out.resize(wn > 0 ? (size_t)wn : 0);
        if (wn > 0) MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), &out[0], wn);
    }
    if (!out.empty() && out[0] == 0xFEFF) out.erase(0, 1);
    return true;
}
inline void ParseIni(const std::wstring& text, Map& out) {
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t e = text.find(L'\n', pos);
        if (e == std::wstring::npos) e = text.size();
        const std::wstring line = Trim(text.substr(pos, e - pos));
        pos = e + 1;
        if (line.empty() || line[0] == L';' || line[0] == L'#' || line[0] == L'[') continue;
        const size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring v = Trim(line.substr(eq + 1));
        if (v.size() >= 2 && v.front() == L'"' && v.back() == L'"') v = v.substr(1, v.size() - 2);
        out[Trim(line.substr(0, eq))] = v;
    }
}
inline void WriteDefaultIni() {   // CREATE_NEW: never overwrites a user's file. Contains settings only.
    std::wstring t =
        L"; Flux Island settings (UTF-8). Saved changes are applied automatically.\r\n"
        L"; Easiest: click the tray icon to open the Settings window.\r\n"
        L"; Position: top-center | top-left | top-right | bottom-center   Theme: auto | dark | light | adaptive\r\n"
        L"; BackdropStyle: $Glass|$Translucent|$Liquid|$Frosted|$Acrylic|None + BlurAmount= TintOpacity= FocusOpacity=\r\n"
        L"; FontFamily: any installed font name (empty = SF Pro if installed, else Segoe UI Variable / Segoe UI).\r\n"
        L"[Settings]\r\n";
    for (const Default& d : kDefaults) { t += d.key; t += L"="; t += d.value; t += L"\r\n"; }
    std::string u8(WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), &u8[0], (int)u8.size(), nullptr, nullptr);
    HANDLE h = CreateFileW(SettingsPath().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0; WriteFile(h, u8.data(), (DWORD)u8.size(), &w, nullptr); CloseHandle(h);
}
// Re-reads settings.ini into memory (creating it with defaults if absent). A failed read keeps old values.
inline bool LoadSettingsFile() {
    const std::wstring p = SettingsPath();
    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) WriteDefaultIni();
    std::wstring text; Map m;
    if (!ReadUtf8File(p, text)) return false;
    ParseIni(text, m);
    std::lock_guard<std::mutex> l(Mu());
    Values().swap(m);
    return true;
}
inline std::wstring DefaultOf(PCWSTR name) {
    for (const Default& d : kDefaults) if (_wcsicmp(d.key, name) == 0) return d.value;
    return L"";
}
inline std::wstring Get(PCWSTR name) {
    { std::lock_guard<std::mutex> l(Mu()); auto it = Values().find(name); if (it != Values().end()) return it->second; }
    return DefaultOf(name);
}
inline bool ParseInt(const std::wstring& raw, int& out) {
    std::wstring s = Trim(raw);
    for (auto& c : s) c = (wchar_t)towlower(c);
    if (s == L"true" || s == L"yes" || s == L"on")  { out = 1; return true; }
    if (s == L"false" || s == L"no" || s == L"off") { out = 0; return true; }
    if (s.empty()) return false;
    wchar_t* end = nullptr; long v = wcstol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end) return false;
    out = (int)v; return true;
}
// Pure text helper (also unit-tested off-device): returns `text` with the first `key=` line replaced by
// `key=value`, or with that line appended when the key is absent. Keeps every other line byte-for-byte.
inline std::wstring ReplaceIniKey(const std::wstring& text, const std::wstring& key, const std::wstring& value) {
    std::wstring out; bool done = false; size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find(L'\n', pos);
        const bool hasNl = e != std::wstring::npos;
        if (!hasNl) e = text.size();
        std::wstring line = text.substr(pos, e - pos);
        std::wstring body = line;
        if (!body.empty() && body.back() == L'\r') body.pop_back();
        const std::wstring t = Trim(body);
        const size_t eq = t.find(L'=');
        if (!done && eq != std::wstring::npos && !t.empty() && t[0] != L';' && t[0] != L'#' && t[0] != L'[' &&
            _wcsicmp(Trim(t.substr(0, eq)).c_str(), key.c_str()) == 0) {
            out += key + L"=" + value + (line.size() != body.size() ? L"\r" : L"");
            done = true;
        } else out += line;
        if (hasNl) out += L'\n';
        pos = e + (hasNl ? 1 : 0);
    }
    if (!done) {
        if (!out.empty() && out.back() != L'\n') out += L"\r\n";
        out += key + L"=" + value + L"\r\n";
    }
    return out;
}
// Persists one setting into settings.ini (temp file + replace, so a crash never leaves a half-written file).
inline bool SetSetting(const std::wstring& key, const std::wstring& value) {
    const std::wstring p = SettingsPath();
    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) WriteDefaultIni();
    std::wstring text;
    if (!ReadUtf8File(p, text)) return false;
    const std::wstring t = ReplaceIniKey(text, key, value);
    std::string u8(WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0, nullptr, nullptr), '\0');
    if (u8.empty()) return false;
    WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), &u8[0], (int)u8.size(), nullptr, nullptr);
    const std::wstring tmp = p + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const BOOL ok = WriteFile(h, u8.data(), (DWORD)u8.size(), &w, nullptr) && w == (DWORD)u8.size();
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}
} // namespace flux

// ---- Windhawk API surface used by the mod (call sites unchanged) ----------------------------------
inline void Wh_Log(PCWSTR fmt, ...) {   // debugger output only; never written to disk
    wchar_t buf[1024];
    va_list ap; va_start(ap, fmt);
    _vsnwprintf_s(buf, _countof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);
    OutputDebugStringW((std::wstring(L"[FluxIsland] ") + buf + L"\n").c_str());
}
inline int Wh_GetIntSetting(PCWSTR name, ...) {
    int v = 0;
    if (flux::ParseInt(flux::Get(name), v)) return v;
    if (flux::ParseInt(flux::DefaultOf(name), v)) return v;
    return 0;
}
inline PCWSTR Wh_GetStringSetting(PCWSTR name, ...) { return _wcsdup(flux::Get(name).c_str()); }
inline void Wh_FreeStringSetting(PCWSTR s) { free((void*)s); }
