// HyperIslandApp host: single instance, tray, settings reload, clean exit.
// Standalone shell for Hyper Island 2.6.0 (c) Tanmay Tiwari, MIT - see LICENSE.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include "hyper_shim.h"
#include <shellapi.h>
#include <objbase.h>
#include <cmath>
#include <wincrypt.h>
#include <commctrl.h>
#include <vector>
#include <set>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "crypt32.lib")

// Defined (global scope) at the end of the converted source.
BOOL WhTool_ModInit();
void WhTool_ModSettingsChanged();
void WhTool_ModUninit();
void HyperApp_FinalCleanup();

namespace {
constexpr wchar_t kTrayClass[] = L"HyperIslandApp.Tray";
constexpr wchar_t kMutexName[] = L"Local\\HyperIslandApp.SingleInstance";
constexpr wchar_t kRunKey[]    = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[]  = L"HyperIslandApp";
constexpr UINT WM_TRAY = WM_APP + 0x500;
constexpr UINT_PTR kReloadTimer = 1;
enum { IDM_SETTINGS = 1, IDM_ABOUT, IDM_EXIT };

UINT g_wmTaskbarCreated = 0;
NOTIFYICONDATAW g_nid = {};
FILETIME g_stamp = {};

FILETIME SettingsStamp() {
    WIN32_FILE_ATTRIBUTE_DATA d = {};
    if (!GetFileAttributesExW(hyperapp::SettingsPath().c_str(), GetFileExInfoStandard, &d)) return FILETIME{};
    return d.ftLastWriteTime;
}
void ReloadNow() {
    if (hyperapp::LoadSettingsFile()) WhTool_ModSettingsChanged();
    g_stamp = SettingsStamp();
}
bool AutostartEnabled() {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}
void SetAutostart(bool on) {   // HKCU only, off by default
    if (!on) { RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue); return; }
    wchar_t exe[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    const std::wstring v = std::wstring(L"\"") + exe + L"\"";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ, v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
}
void AddTray(HWND hwnd) {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid); g_nid.hWnd = hwnd; g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    wcscpy_s(g_nid.szTip, L"HyperIslandApp");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    g_nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
}
// ---- Settings window (Windows-settings style page). Every change is saved to settings.ini and applied live. ----
struct Choice { const wchar_t* label; const wchar_t* value; };
constexpr Choice kPositions[] = {{L"Top center", L"top-center"}, {L"Top left", L"top-left"},
                                 {L"Top right", L"top-right"}, {L"Bottom center", L"bottom-center"}};
// "Glass blur" = how strongly the island isolates what is behind it (blur radius + tint density).
constexpr Choice kBlurs[] = {
    {L"Clear glass (light blur)",   L"$Glass TintOpacity=0.30 FocusOpacity=0.50"},
    {L"Soft (blur 15)",             L"$Translucent TintOpacity=0.18 FocusOpacity=0.42"},
    {L"Liquid glass (default)",     L"$Liquid TintOpacity=0.34 FocusOpacity=0.55"},
    {L"Frosted (blur 20)",          L"$Frosted TintOpacity=0.52 FocusOpacity=0.68"},
    {L"Strong isolation (blur 30)", L"$Acrylic TintOpacity=0.42 FocusOpacity=0.62"},
    {L"Solid (no blur)",            L"None"}};
constexpr Choice kThemes[] = {{L"Auto (follow Windows)", L"auto"}, {L"Dark", L"dark"},
                              {L"Light", L"light"}, {L"Adaptive (follow background)", L"adaptive"}};
constexpr Choice kSizes[] = {{L"85%", L"0.85"}, {L"100%", L"1.0"}, {L"115%", L"1.15"}, {L"130%", L"1.3"}};
struct Toggle { int id; const wchar_t* label; const wchar_t* key; };
constexpr int ID_POS = 1001, ID_BLUR = 1002, ID_THEME = 1003, ID_SIZE = 1004, ID_FONT = 1005,
              ID_OPACITY = 1006, ID_OPLABEL = 1007, ID_AUTOSTART = 1100;
constexpr Toggle kToggles[] = {
    {1101, L"Bouncy spring animation",            L"SpringBounce"},
    {1102, L"Liquid glass highlights",            L"LiquidGlass"},
    {1103, L"Always on top",                      L"AlwaysOnTop"},
    {1104, L"Notification popups",                L"NotificationPopups"},
    {1105, L"Clipboard history (memory only)",    L"ClipboardHistory"},
    {1106, L"Capture volume keys (skin the OSD)", L"CaptureVolumeKeys"}};
constexpr wchar_t kSettingsClass[] = L"HyperIslandApp.Settings";
HWND g_settings = nullptr;
HFONT g_fontUi = nullptr, g_fontHead = nullptr;

bool SameText(const std::wstring& a, const wchar_t* b) { return _wcsicmp(hyperapp::Trim(a).c_str(), b) == 0; }
bool SameNumber(const std::wstring& a, const wchar_t* b) { return fabs(_wtof(a.c_str()) - _wtof(b)) < 0.005; }
bool BoolSetting(const wchar_t* key) {
    int v = 0;
    if (hyperapp::ParseInt(hyperapp::Get(key), v)) return v != 0;
    return hyperapp::ParseInt(hyperapp::DefaultOf(key), v) && v != 0;
}
template <size_t N>
void FillCombo(HWND cb, const Choice (&items)[N], const wchar_t* key, bool numeric) {
    const std::wstring cur = hyperapp::Get(key);
    int sel = -1;
    for (size_t i = 0; i < N; ++i) {
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)items[i].label);
        if (sel < 0 && (numeric ? SameNumber(cur, items[i].value) : SameText(cur, items[i].value))) sel = (int)i;
    }
    SendMessageW(cb, CB_SETCURSEL, sel < 0 ? 0 : sel, 0);
}
template <size_t N>
void ApplyComboChoice(HWND cb, const Choice (&items)[N], const wchar_t* key) {
    const LRESULT i = SendMessageW(cb, CB_GETCURSEL, 0, 0);
    if (i < 0 || (size_t)i >= N) return;
    hyperapp::SetSetting(key, items[i].value);
    ReloadNow();
}
int CALLBACK CollectFont(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp) {
    if (lf->lfFaceName[0] && lf->lfFaceName[0] != L'@') ((std::set<std::wstring>*)lp)->insert(lf->lfFaceName);
    return 1;
}
void FillFontCombo(HWND cb) {
    std::set<std::wstring> names;
    HDC dc = GetDC(nullptr);
    LOGFONTW lf = {}; lf.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &lf, CollectFont, (LPARAM)&names, 0);
    ReleaseDC(nullptr, dc);
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"(Default: SF Pro / Segoe UI Variable)");
    for (const std::wstring& n : names) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)n.c_str());
    const std::wstring cur = hyperapp::Trim(hyperapp::Get(L"FontFamily"));
    LRESULT i = cur.empty() ? 0 : SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)cur.c_str());
    SendMessageW(cb, CB_SETCURSEL, i == CB_ERR ? 0 : i, 0);
}
void ApplyFont(HWND cb) {
    const LRESULT i = SendMessageW(cb, CB_GETCURSEL, 0, 0);
    if (i < 0) return;
    std::wstring v;
    if (i > 0) {
        wchar_t buf[256] = {};
        SendMessageW(cb, CB_GETLBTEXT, (WPARAM)i, (LPARAM)buf);
        v = buf;
    }
    hyperapp::SetSetting(L"FontFamily", v);
    ReloadNow();
}
void ShowAbout(HWND hwnd) {
    MessageBoxW(hwnd,
        L"HyperIslandApp 2.6.0\n"
        L"Liquid Glass Dynamic Island for Windows - 100% offline (no networking code).\n\n"
        L"Based on Hyper Island by Tanmay Tiwari (MIT License).",
        L"About HyperIslandApp", MB_OK | MB_ICONINFORMATION);
}
// Reads the signer's display name from the exe's embedded Authenticode signature. Purely local (no revocation or
// network lookups); empty when the file is unsigned.
std::wstring SignerName() {
    wchar_t path[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    HCERTSTORE store = nullptr; HCRYPTMSG msg = nullptr; DWORD enc = 0, ct = 0, fmt = 0;
    if (!CryptQueryObject(CERT_QUERY_OBJECT_FILE, path, CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED_EMBED,
                          CERT_QUERY_FORMAT_FLAG_BINARY, 0, &enc, &ct, &fmt, &store, &msg, nullptr)) return L"";
    std::wstring name;
    DWORD sz = 0;
    if (CryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, nullptr, &sz) && sz) {
        std::vector<BYTE> buf(sz);
        if (CryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, buf.data(), &sz)) {
            const CMSG_SIGNER_INFO* si = (const CMSG_SIGNER_INFO*)buf.data();
            CERT_INFO ci = {};
            ci.Issuer = si->Issuer; ci.SerialNumber = si->SerialNumber;
            PCCERT_CONTEXT cc = CertFindCertificateInStore(store, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, 0,
                                                           CERT_FIND_SUBJECT_CERT, &ci, nullptr);
            if (cc) {
                wchar_t n[256] = {};
                CertGetNameStringW(cc, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, n, ARRAYSIZE(n));
                name = n;
                CertFreeCertificateContext(cc);
            }
        }
    }
    if (store) CertCloseStore(store, 0);
    if (msg) CryptMsgClose(msg);
    return name;
}
void UpdateOpacityLabel(HWND wnd) {
    const int pos = (int)SendDlgItemMessageW(wnd, ID_OPACITY, TBM_GETPOS, 0, 0);
    wchar_t t[16]; swprintf_s(t, L"%d%%", pos);
    SetDlgItemTextW(wnd, ID_OPLABEL, t);
}
void BuildSettingsControls(HWND wnd) {
    const UINT dpi = GetDpiForWindow(wnd);
    auto S = [dpi](int v) { return MulDiv(v, (int)dpi, 96); };
    NONCLIENTMETRICSW ncm = {}; ncm.cbSize = sizeof(ncm);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, dpi);
    g_fontUi = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW hf = ncm.lfMessageFont; hf.lfWeight = FW_SEMIBOLD; hf.lfHeight = hf.lfHeight * 12 / 10;
    g_fontHead = CreateFontIndirectW(&hf);

    const int mx = 24, labW = 190, ctlW = 250, rowH = 32;
    int y = 18;
    auto make = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int yy, int w, int h, int id, HFONT f) {
        HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(yy), S(w), S(h), wnd,
                                 (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
        if (c) SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        return c;
    };
    auto header = [&](const wchar_t* t) { make(L"STATIC", t, SS_LEFT, mx, y, labW + ctlW, 26, -1, g_fontHead); y += 34; };
    auto row = [&](const wchar_t* label, int id, DWORD extra = 0) {
        make(L"STATIC", label, SS_LEFT, mx, y + 5, labW, 22, -1, g_fontUi);
        HWND c = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | extra, mx + labW, y, ctlW, 300, id, g_fontUi);
        y += rowH + 6;
        return c;
    };
    header(L"Appearance");
    FillCombo(row(L"Position", ID_POS), kPositions, L"Position", false);
    FillCombo(row(L"Glass blur / isolation", ID_BLUR), kBlurs, L"BackdropStyle", false);
    FillCombo(row(L"Theme", ID_THEME), kThemes, L"Theme", false);
    FillCombo(row(L"Size", ID_SIZE), kSizes, L"SizeScale", true);
    FillFontCombo(row(L"Font (applies after restart)", ID_FONT));
    make(L"STATIC", L"Opacity", SS_LEFT, mx, y + 5, labW, 22, -1, g_fontUi);
    HWND tb = make(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, mx + labW - 4, y, ctlW - 52, 30, ID_OPACITY, g_fontUi);
    make(L"STATIC", L"100%", SS_RIGHT, mx + labW + ctlW - 46, y + 5, 46, 22, ID_OPLABEL, g_fontUi);
    if (tb) {
        SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELPARAM(35, 100));
        const std::wstring cur = hyperapp::Get(L"PillOpacity");
        int pct = (int)(_wtof(cur.c_str()) * 100.0 + 0.5);
        SendMessageW(tb, TBM_SETPOS, TRUE, pct < 35 ? 35 : (pct > 100 ? 100 : pct));
        UpdateOpacityLabel(wnd);
    }
    y += rowH + 14;
    header(L"Behavior");
    for (const Toggle& t : kToggles) {
        HWND c = make(L"BUTTON", t.label, BS_AUTOCHECKBOX | WS_TABSTOP, mx, y, labW + ctlW, 24, t.id, g_fontUi);
        if (c) SendMessageW(c, BM_SETCHECK, BoolSetting(t.key) ? BST_CHECKED : BST_UNCHECKED, 0);
        y += 30;
    }
    HWND as = make(L"BUTTON", L"Start with Windows", BS_AUTOCHECKBOX | WS_TABSTOP, mx, y, labW + ctlW, 24, ID_AUTOSTART, g_fontUi);
    if (as) SendMessageW(as, BM_SETCHECK, AutostartEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    y += 40;
    header(L"About and signature");
    {
        const std::wstring signer = SignerName();
        const std::wstring sig = signer.empty() ? std::wstring(L"Digital signature: not signed (unsigned build)")
                                                : L"Digital signature: signed by " + signer;
        make(L"STATIC", sig.c_str(), SS_LEFT, mx, y, labW + ctlW, 22, -1, g_fontUi); y += 26;
        make(L"STATIC", L"HyperIslandApp 2.6.0 - 100% offline, no networking code", SS_LEFT, mx, y, labW + ctlW, 22, -1, g_fontUi); y += 26;
        make(L"STATIC", L"Based on Hyper Island by Tanmay Tiwari (MIT License)", SS_LEFT, mx, y, labW + ctlW, 22, -1, g_fontUi); y += 36;
    }
    make(L"STATIC", L"Changes are saved and applied instantly.", SS_LEFT, mx, y + 6, 300, 22, -1, g_fontUi);
    make(L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP, mx + labW + ctlW - 96, y, 96, 30, IDCANCEL, g_fontUi);
    y += 30 + 20;

    RECT r = {0, 0, S(mx * 2 + labW + ctlW), S(y)};
    AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(wnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(wnd, GWL_EXSTYLE), dpi);
    const int w = r.right - r.left, h = r.bottom - r.top;
    MONITORINFO mi = {sizeof(mi)};
    POINT cur = {}; GetCursorPos(&cur);
    GetMonitorInfoW(MonitorFromPoint(cur, MONITOR_DEFAULTTOPRIMARY), &mi);
    SetWindowPos(wnd, nullptr, mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2,
                 mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}
LRESULT CALLBACK SettingsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE: BuildSettingsControls(h); return 0;
        case WM_COMMAND: {
            const int id = LOWORD(w), code = HIWORD(w);
            HWND src = (HWND)l;
            if (id == IDCANCEL) { DestroyWindow(h); return 0; }
            if (code == CBN_SELCHANGE && src) {
                switch (id) {
                    case ID_POS:   ApplyComboChoice(src, kPositions, L"Position"); break;
                    case ID_BLUR:  ApplyComboChoice(src, kBlurs, L"BackdropStyle"); break;
                    case ID_THEME: ApplyComboChoice(src, kThemes, L"Theme"); break;
                    case ID_SIZE:  ApplyComboChoice(src, kSizes, L"SizeScale"); break;
                    case ID_FONT:  ApplyFont(src); break;
                }
                return 0;
            }
            if (code == BN_CLICKED && src) {
                const bool on = SendMessageW(src, BM_GETCHECK, 0, 0) == BST_CHECKED;
                if (id == ID_AUTOSTART) { SetAutostart(on); return 0; }
                for (const Toggle& t : kToggles)
                    if (t.id == id) { hyperapp::SetSetting(t.key, on ? L"true" : L"false"); ReloadNow(); break; }
                return 0;
            }
            break;
        }
        case WM_HSCROLL:
            if ((HWND)l == GetDlgItem(h, ID_OPACITY)) {
                UpdateOpacityLabel(h);
                if (LOWORD(w) != TB_THUMBTRACK) {   // while dragging only the label moves; apply on release / key
                    const int pos = (int)SendDlgItemMessageW(h, ID_OPACITY, TBM_GETPOS, 0, 0);
                    wchar_t v[16]; swprintf_s(v, L"%.2f", pos / 100.0);
                    hyperapp::SetSetting(L"PillOpacity", v);
                    ReloadNow();
                }
                return 0;
            }
            break;
        case WM_DESTROY:
            g_settings = nullptr;
            if (g_fontUi) { DeleteObject(g_fontUi); g_fontUi = nullptr; }
            if (g_fontHead) { DeleteObject(g_fontHead); g_fontHead = nullptr; }
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void OpenSettings() {
    if (g_settings) {
        ShowWindow(g_settings, SW_RESTORE);
        SetForegroundWindow(g_settings);
        return;
    }
    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_BAR_CLASSES};
        InitCommonControlsEx(&icc);
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc); wc.lpfnWndProc = SettingsProc; wc.hInstance = inst; wc.lpszClassName = kSettingsClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
        wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }
    g_settings = CreateWindowExW(WS_EX_CONTROLPARENT, kSettingsClass, L"HyperIslandApp Settings",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 520, 640, nullptr, nullptr, inst, nullptr);
    if (!g_settings) return;
    ShowWindow(g_settings, SW_SHOW);
    SetForegroundWindow(g_settings);
}
void ShowMenu(HWND hwnd) {
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, IDM_SETTINGS, L"Settings");
    SetMenuDefaultItem(m, IDM_SETTINGS, FALSE);
    AppendMenuW(m, MF_STRING, IDM_ABOUT, L"About");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    const UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
        case IDM_SETTINGS: OpenSettings(); break;
        case IDM_ABOUT: ShowAbout(hwnd); break;
        case IDM_EXIT: PostQuitMessage(0); break;
    }
}
LRESULT CALLBACK TrayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g_wmTaskbarCreated && m == g_wmTaskbarCreated) { AddTray(h); return 0; }
    switch (m) {
        case WM_TRAY:
            switch (LOWORD(l)) {
                case WM_CONTEXTMENU: case WM_RBUTTONUP: ShowMenu(h); break;      // right click: menu
                case NIN_SELECT: case NIN_KEYSELECT: case WM_LBUTTONUP: OpenSettings(); break;   // left click: settings window
            }
            return 0;
        case WM_TIMER:
            if (w == kReloadTimer) {
                KillTimer(h, kReloadTimer);
                const FILETIME now = SettingsStamp();
                if (CompareFileTime(&now, &g_stamp) != 0) ReloadNow();
            }
            return 0;
        case WM_ENDSESSION: if (w) PostQuitMessage(0); return 0;
        case WM_CLOSE: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, kMutexName);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(mutex); return 0; }

    // The mod's threads create their own apartments; the main thread needs one so StopThreads() may
    // release the audio COM objects that the render thread created.
    const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    hyperapp::LoadSettingsFile();                 // writes settings.ini with defaults on first run
    g_stamp = SettingsStamp();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc); wc.lpfnWndProc = TrayProc; wc.hInstance = inst; wc.lpszClassName = kTrayClass;
    RegisterClassExW(&wc);
    // Hidden top-level window (NOT message-only: those never receive the TaskbarCreated broadcast).
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kTrayClass, L"HyperIslandApp", WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, inst, nullptr);
    if (!hwnd) { UnregisterClassW(kTrayClass, inst); CloseHandle(mutex); return 1; }
    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    AddTray(hwnd);

    if (!WhTool_ModInit()) {
        MessageBoxW(nullptr, L"HyperIslandApp could not start its worker threads.", L"HyperIslandApp", MB_ICONERROR);
        Shell_NotifyIconW(NIM_DELETE, &g_nid); DestroyWindow(hwnd);
        UnregisterClassW(kTrayClass, inst); CloseHandle(mutex);
        return 2;
    }

    HANDLE change = FindFirstChangeNotificationW(hyperapp::DataDir().c_str(), FALSE,
        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE);
    if (change == INVALID_HANDLE_VALUE) change = nullptr;

    int exitCode = 0;
    for (bool run = true; run;) {
        const DWORD n = change ? 1 : 0;
        const DWORD w = MsgWaitForMultipleObjects(n, &change, FALSE, INFINITE, QS_ALLINPUT);
        if (n && w == WAIT_OBJECT_0) {         // anything in the data dir changed: only react to settings.ini
            FindNextChangeNotification(change);
            const FILETIME now = SettingsStamp();
            if (CompareFileTime(&now, &g_stamp) != 0) SetTimer(hwnd, kReloadTimer, 250, nullptr);  // debounce
        }
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { exitCode = (int)msg.wParam; run = false; break; }
            if (g_settings && IsDialogMessageW(g_settings, &msg)) continue;   // Tab / Esc in the settings window
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    }

    // ---- Exit path ----
    if (g_settings) DestroyWindow(g_settings);
    KillTimer(hwnd, kReloadTimer);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    if (change) FindCloseChangeNotification(change);
    WhTool_ModUninit();     // joins all threads: render (unregisters overlay+blur classes), input-hook thread
                            // (unhooks WH_KEYBOARD_LL / WH_MOUSE_LL), notification thread (drops the
                            // UserNotificationListener), audio watcher, focus overlay (unregisters its class)
    HyperApp_FinalCleanup();    // unregisters the glass-prompt class
    DestroyWindow(hwnd);
    UnregisterClassW(kTrayClass, inst);
    CloseHandle(mutex);
    if (SUCCEEDED(hrCo)) CoUninitialize();
    ExitProcess((UINT)exitCode);  // same as the mod's Wh_ModUninit; skips static dtors racing detached threads
}
