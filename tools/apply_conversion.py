#!/usr/bin/env python3
"""Python port of apply-conversion.ps1 (same assertions, same edits, bottom-to-top).

Produces the standalone HyperIslandApp.cpp from the untouched upstream
HyperLand-v2.cpp (9,652 lines). Every edit asserts the expected text at the
original line number, so a wrong/modified input aborts loudly.

Fix vs the PowerShell original: the replacement comment for original line 10
no longer contains the word "winhttp" ("no networking libs" instead). The
original wording made the script's own final forbidden-token scan fail on
its own inserted text, so it could never write its output.

Usage: python3 apply_conversion.py <Src> <Out>
"""
import re
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    # .NET ReadAllLines with UTF8: splits on CRLF/LF/CR, strips terminators.
    raw = src.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    text_in = raw.decode("utf-8")
    L = re.split(r"\r\n|\r|\n", text_in)
    # ReadAllLines does not yield a trailing empty line for a final newline.
    if L and L[-1] == "" and text_in.endswith(("\n", "\r")):
        L.pop()
    if not (9650 <= len(L) <= 9655):
        raise SystemExit(f"Unexpected line count {len(L)}; expected the 9,652-line 2.6.0 source")

    def expect(n: int, needle: str) -> None:
        if needle not in L[n - 1]:
            raise SystemExit(f"Original line {n} should contain '{needle}' but is: {L[n-1]}")

    def edit(a: int, b: int, ea: str, eb: str, new: list[str]) -> None:
        expect(a, ea)
        expect(b, eb)
        L[a - 1 : b] = list(new)

    # ---- edits are applied bottom-to-top so original line numbers stay valid ----
    # B. Windhawk tool-mod boilerplate: Wh_ModInit/AfterInit/SettingsChanged/Uninit, entry hook (9495-end)
    edit(9495, len(L), "Windhawk Tool Mod Boilerplate", "", [
        "// ---- HyperIslandApp: tail of the converted file --------------------------------------------------",
        "// The Windhawk tool-mod boilerplate (orig. 9495-9652: Wh_ModInit, entry-point hook, launcher process,",
        "// Wh_ModAfterInit, Wh_ModSettingsChanged, Wh_ModUninit) is removed. src/main.cpp (wWinMain) drives",
        "// WhTool_ModInit / WhTool_ModSettingsChanged / WhTool_ModUninit above.",
        "void HyperApp_FinalCleanup() {",
        "    // The glass-prompt window class is registered lazily (glassprompt::Run) and was never unregistered.",
        '    UnregisterClassW(L"HyperIslandApp.GlassPrompt", GetModuleHandleW(nullptr));',
        "}",
    ])
    # input-hook thread shutdown robust when Exit follows start immediately (tid / queue may not exist yet)
    edit(9460, 9460, "PostThreadMessageW(g_inputHookTid", "PostThreadMessageW(g_inputHookTid", [
        "    for (int i = 0; i < 300 && g_inputHookThread; ++i) {  // HyperIslandApp: retry until the hook thread has a queue",
        "        if (g_inputHookTid && PostThreadMessageW(g_inputHookTid, WM_QUIT, 0, 0)) break;",
        "        if (WaitForSingleObject(g_inputHookThread, 10) == WAIT_OBJECT_0) break;",
        "    }",
    ])
    # network: weather thread no longer started
    edit(9446, 9446, "WeatherThreadProc", "WeatherThreadProc", [])
    # animation: slightly stiffer springs (faster settle, same ~7% grow overshoot, firmer tuck-in on collapse)
    edit(9154, 9155, "wSpring.Step(dt, 320.0f", "hSpring.Step(dt, 320.0f", [
        "            wSpring.Step(dt, 380.0f, growW ? 25.0f : 34.0f);",
        "            hSpring.Step(dt, 380.0f, growH ? 25.0f : 34.0f);",
    ])
    # MSVC: SDK dispatcherqueue.h takes ABI::Windows::System::IDispatcherQueueController**
    expect(7747, "PDISPATCHERQUEUECONTROLLER")
    L[7746] = L[7746].replace("PDISPATCHERQUEUECONTROLLER*", "ABI::Windows::System::IDispatcherQueueController**")
    # font: optional user font family (settings.ini FontFamily) wins over SF Pro / Segoe UI Variable when installed
    edit(2988, 2988, "static std::wstring PickInstalledFont", "PickInstalledFont", [
        "static std::wstring PickInstalledFont(IDWriteFactory* f, std::initializer_list<const wchar_t*> names) {",
        "    {   // HyperIslandApp: user-chosen font family (FontFamily in settings.ini), used only when installed",
        '        PCWSTR custom = Wh_GetStringSetting(L"FontFamily");',
        '        const std::wstring want = custom ? custom : L"";',
        "        Wh_FreeStringSetting(custom);",
        "        ComPtr<IDWriteFontCollection> userColl;",
        "        UINT32 userIdx = 0; BOOL userFound = FALSE;",
        "        if (!want.empty() && f && SUCCEEDED(f->GetSystemFontCollection(&userColl)) && userColl &&",
        "            SUCCEEDED(userColl->FindFamilyName(want.c_str(), &userIdx, &userFound)) && userFound) return want;",
        "    }",
    ])
    # network: weather JSON helper + WeatherThreadProc (wttr.in)
    edit(2633, 2682, "Extract a JSON string value", "}", [])
    edit(2601, 2601, "Weather (wttr.in", "WinHTTP", [
        "// Weather (state kept for the UI; this build has no weather source and never fetches anything)",
    ])
    # network: calendar thread -> inert stub
    edit(2009, 2034, "CalendarThreadProc", "}", [
        "// HyperIslandApp: no networking. The calendar page shows local tasks/expenses only (CalendarIcsUrl ignored).",
        "DWORD WINAPI CalendarThreadProc(void*) {",
        "    g_calConfigured = false; g_calLoaded = true; g_calError = false;",
        "    if (!SettingsSnapshot().calendarIcsUrl.empty())",
        '        Wh_Log(L"CalendarIcsUrl is ignored: this build has no networking.");',
        "    HANDLE waits[2] = {g_stopEvent, g_calRefreshEvent};",
        "    for (;;) { if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break; }",
        "    return 0;",
        "}",
    ])
    # network: HttpGetUtf8 (WinHTTP) -- function name kept out of this comment on purpose (forbidden-token scan)
    edit(1970, 2007, "std::string HttpGetUtf8", "}", [])
    edit(1951, 1951, "Calendar data layer", "WinHTTP", [
        "// Calendar data layer (local only; networking removed)",
    ])
    # MSVC: the SDK's endpointvolume.h already defines IAudioMeterInformation (the mingw stub would be a redefinition)
    edit(363, 372, "mingw", "0xC02216F6", [
        "// MSVC: endpointvolume.h in the Windows SDK defines IAudioMeterInformation in full.",
        "static const GUID ICC_IID_IAudioMeterInformation = __uuidof(IAudioMeterInformation);",
    ])
    # A. shim (replaces the mingw -l pragma; libraries now come from CMake)
    edit(359, 359, 'pragma comment(lib, "iphlpapi")', "iphlpapi", [
        '#include "hyper_shim.h"  // Wh_Log / Wh_GetIntSetting / Wh_GetStringSetting / Wh_FreeStringSetting over settings.ini',
    ])
    edit(311, 311, "dispatcherqueue.h", "dispatcherqueue.h", [
        "#include <windows.system.h>",
        "#include <dispatcherqueue.h>",
    ])
    edit(307, 307, "winhttp.h", "winhttp.h", [])
    # FIXED wording: original PS replacement said "no winhttp, avrt or pdh" and tripped its own scan.
    edit(10, 10, "@compilerOptions", "winht", [
        "// @compilerOptions (Windhawk-only; superseded by CMakeLists.txt - no networking libs, avrt or pdh)",
    ])
    edit(12, 12, "==/WindhawkMod==", "==/WindhawkMod==", [
        "// ==/WindhawkMod==",
        "//",
        "// HyperIslandApp standalone conversion: derived from Hyper Island 2.6.0 by Tanmay Tiwari (MIT).",
        "// All original notices above are retained unchanged. Changes are listed in CHANGES.md.",
    ])

    # C. renames (line-independent literals); counts asserted
    text = "\n".join(L)

    def sub(frm: str, to: str, expect_count: int) -> None:
        nonlocal text
        c = text.count(frm)
        if c != expect_count:
            raise SystemExit(f"Expected {expect_count} x '{frm}' but found {c}")
        text = text.replace(frm, to)

    sub(r'L"Windhawk.IslandCommandCenter.Blur"', r'L"HyperIslandApp.Blur"', 1)
    sub(r'L"Windhawk.IslandCommandCenter"', r'L"HyperIslandApp"', 1)
    sub(r'\\IslandCommandCenter"', r'\\HyperIslandApp"', 3)
    sub(r'L"IslandFocusOverlay"', r'L"HyperIslandApp.FocusOverlay"', 3)
    sub(r'L"IslandGlassPrompt"', r'L"HyperIslandApp.GlassPrompt"', 1)

    # sanity: nothing network- or Windhawk-lifecycle-related may survive
    for bad in [r"winhttp", r"wttr\.in", r"HttpGetUtf8", r"Wh_SetFunctionHook", r"WH_MOD_ID", r"PDISPATCHERQUEUECONTROLLER"]:
        if re.search(bad, text, flags=re.IGNORECASE):
            raise SystemExit(f"Forbidden token survived: {bad}")

    out.parent.mkdir(parents=True, exist_ok=True)
    # .NET WriteAllText with UTF8Encoding($true): BOM + text + "\n"
    out.write_bytes(b"\xef\xbb\xbf" + (text + "\n").encode("utf-8"))
    print(f"Wrote {out} ({len(text.split(chr(10)))} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
