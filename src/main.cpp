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
enum { IDM_OPEN = 1, IDM_RELOAD, IDM_AUTOSTART, IDM_EXIT };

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
void OpenSettingsFile() {
    const std::wstring arg = L"\"" + hyperapp::SettingsPath() + L"\"";
    ShellExecuteW(nullptr, L"open", L"notepad.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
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
void ShowMenu(HWND hwnd) {
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, IDM_OPEN, L"Open settings file");
    AppendMenuW(m, MF_STRING, IDM_RELOAD, L"Reload settings");
    AppendMenuW(m, MF_STRING | (AutostartEnabled() ? MF_CHECKED : 0), IDM_AUTOSTART, L"Start with Windows");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    const UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
        case IDM_OPEN: OpenSettingsFile(); break;
        case IDM_RELOAD: ReloadNow(); break;
        case IDM_AUTOSTART: SetAutostart(!AutostartEnabled()); break;
        case IDM_EXIT: PostQuitMessage(0); break;
    }
}
LRESULT CALLBACK TrayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g_wmTaskbarCreated && m == g_wmTaskbarCreated) { AddTray(h); return 0; }
    switch (m) {
        case WM_TRAY:
            switch (LOWORD(l)) { case WM_CONTEXTMENU: case WM_RBUTTONUP: case NIN_SELECT: case NIN_KEYSELECT: ShowMenu(h); }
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
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    }

    // ---- Exit path ----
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
