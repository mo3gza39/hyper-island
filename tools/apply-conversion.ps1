<# Produces the standalone HyperIslandApp.cpp from the untouched upstream HyperLand-v2.cpp (9,652/9,653 lines).
   Every edit asserts the expected text at the original line number, so a wrong/modified input aborts loudly. #>
param([Parameter(Mandatory)][string]$Src, [Parameter(Mandatory)][string]$Out)
$ErrorActionPreference = 'Stop'
$L = [System.Collections.Generic.List[string]]::new()
$L.AddRange([IO.File]::ReadAllLines($Src, [Text.Encoding]::UTF8))
if ($L.Count -lt 9650 -or $L.Count -gt 9655) { throw "Unexpected line count $($L.Count); expected the 9,652-line 2.6.0 source" }
function Expect([int]$n, [string]$needle) {
  if (-not $L[$n-1].Contains($needle)) { throw "Original line $n should contain '$needle' but is: $($L[$n-1])" } }
function Edit([int]$a, [int]$b, [string]$ea, [string]$eb, [string[]]$new) {
  Expect $a $ea; Expect $b $eb
  $L.RemoveRange($a-1, $b-$a+1)
  if ($new -and $new.Count) { $L.InsertRange($a-1, [string[]]$new) } }
function Count([string]$s) { ($L | Where-Object { $_.Contains($s) }).Count }

# ---- edits are applied bottom-to-top so original line numbers stay valid ----
# B. Windhawk tool-mod boilerplate: Wh_ModInit/AfterInit/SettingsChanged/Uninit, entry hook (9495-end)
Edit 9495 $L.Count 'Windhawk Tool Mod Boilerplate' '' @(
'// ---- HyperIslandApp: tail of the converted file --------------------------------------------------',
'// The Windhawk tool-mod boilerplate (orig. 9495-9652: Wh_ModInit, entry-point hook, launcher process,',
'// Wh_ModAfterInit, Wh_ModSettingsChanged, Wh_ModUninit) is removed. src/main.cpp (wWinMain) drives',
'// WhTool_ModInit / WhTool_ModSettingsChanged / WhTool_ModUninit above.',
'void HyperApp_FinalCleanup() {',
'    // The glass-prompt window class is registered lazily (glassprompt::Run) and was never unregistered.',
'    UnregisterClassW(L"HyperIslandApp.GlassPrompt", GetModuleHandleW(nullptr));',
'}')
# input-hook thread shutdown robust when Exit follows start immediately (tid / queue may not exist yet)
Edit 9460 9460 'PostThreadMessageW(g_inputHookTid' 'PostThreadMessageW(g_inputHookTid' @(
'    for (int i = 0; i < 300 && g_inputHookThread; ++i) {  // HyperIslandApp: retry until the hook thread has a queue',
'        if (g_inputHookTid && PostThreadMessageW(g_inputHookTid, WM_QUIT, 0, 0)) break;',
'        if (WaitForSingleObject(g_inputHookThread, 10) == WAIT_OBJECT_0) break;',
'    }')
# network: weather thread no longer started
Edit 9446 9446 'WeatherThreadProc' 'WeatherThreadProc' @()
# animation: slightly stiffer springs (faster settle, same ~7% grow overshoot, firmer tuck-in on collapse)
Edit 9154 9155 'wSpring.Step(dt, 320.0f' 'hSpring.Step(dt, 320.0f' @(
'            wSpring.Step(dt, 380.0f, growW ? 25.0f : 34.0f);',
'            hSpring.Step(dt, 380.0f, growH ? 25.0f : 34.0f);')
# MSVC: SDK dispatcherqueue.h takes ABI::Windows::System::IDispatcherQueueController**
Expect 7747 'PDISPATCHERQUEUECONTROLLER'
$L[7746] = $L[7746].Replace('PDISPATCHERQUEUECONTROLLER*', 'ABI::Windows::System::IDispatcherQueueController**')
# font: optional user font family (settings.ini FontFamily) wins over SF Pro / Segoe UI Variable when installed
Edit 2988 2988 'static std::wstring PickInstalledFont' 'PickInstalledFont' @(
'static std::wstring PickInstalledFont(IDWriteFactory* f, std::initializer_list<const wchar_t*> names) {',
'    {   // HyperIslandApp: user-chosen font family (FontFamily in settings.ini), used only when installed',
'        PCWSTR custom = Wh_GetStringSetting(L"FontFamily");',
'        const std::wstring want = custom ? custom : L"";',
'        Wh_FreeStringSetting(custom);',
'        ComPtr<IDWriteFontCollection> userColl;',
'        UINT32 userIdx = 0; BOOL userFound = FALSE;',
'        if (!want.empty() && f && SUCCEEDED(f->GetSystemFontCollection(&userColl)) && userColl &&',
'            SUCCEEDED(userColl->FindFamilyName(want.c_str(), &userIdx, &userFound)) && userFound) return want;',
'    }')
# network: weather JSON helper + WeatherThreadProc (wttr.in)
Edit 2633 2682 'Extract a JSON string value' '}' @()
Edit 2601 2601 'Weather (wttr.in' 'WinHTTP' @('// Weather (state kept for the UI; this build has no weather source and never fetches anything)')
# network: calendar thread -> inert stub
Edit 2009 2034 'CalendarThreadProc' '}' @(
'// HyperIslandApp: no networking. The calendar page shows local tasks/expenses only (CalendarIcsUrl ignored).',
'DWORD WINAPI CalendarThreadProc(void*) {',
'    g_calConfigured = false; g_calLoaded = true; g_calError = false;',
'    if (!SettingsSnapshot().calendarIcsUrl.empty())',
'        Wh_Log(L"CalendarIcsUrl is ignored: this build has no networking.");',
'    HANDLE waits[2] = {g_stopEvent, g_calRefreshEvent};',
'    for (;;) { if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break; }',
'    return 0;',
'}')
# network: HttpGetUtf8 (WinHTTP)
Edit 1970 2007 'std::string HttpGetUtf8' '}' @()
Edit 1951 1951 'Calendar data layer' 'WinHTTP' @('// Calendar data layer (local only; networking removed)')
# MSVC: the SDK's endpointvolume.h already defines IAudioMeterInformation (the mingw stub would be a redefinition)
Edit 363 372 'mingw' '0xC02216F6' @(
'// MSVC: endpointvolume.h in the Windows SDK defines IAudioMeterInformation in full.',
'static const GUID ICC_IID_IAudioMeterInformation = __uuidof(IAudioMeterInformation);')
# A. shim (replaces the mingw -l pragma; libraries now come from CMake)
Edit 359 359 'pragma comment(lib, "iphlpapi")' 'iphlpapi' @('#include "hyper_shim.h"  // Wh_Log / Wh_GetIntSetting / Wh_GetStringSetting / Wh_FreeStringSetting over settings.ini')
Edit 311 311 'dispatcherqueue.h' 'dispatcherqueue.h' @('#include <windows.system.h>','#include <dispatcherqueue.h>')
Edit 307 307 'winhttp.h' 'winhttp.h' @()
Edit 10 10 '@compilerOptions' 'winht' @('// @compilerOptions (Windhawk-only; superseded by CMakeLists.txt - no networking libs, avrt or pdh)')
Edit 12 12 '==/WindhawkMod==' '==/WindhawkMod==' @(
'// ==/WindhawkMod==',
'//',
'// HyperIslandApp standalone conversion: derived from Hyper Island 2.6.0 by Tanmay Tiwari (MIT).',
'// All original notices above are retained unchanged. Changes are listed in CHANGES.md.')

# C. renames (line-independent literals); counts asserted
$text = ($L -join "`n")
function Sub([string]$from, [string]$to, [int]$expect) {
  $c = ([regex]::Matches($text, [regex]::Escape($from))).Count
  if ($c -ne $expect) { throw "Expected $expect x '$from' but found $c" }
  $script:text = $text.Replace($from, $to) }
Sub 'L"Windhawk.IslandCommandCenter.Blur"' 'L"HyperIslandApp.Blur"' 1
Sub 'L"Windhawk.IslandCommandCenter"'      'L"HyperIslandApp"' 1
Sub '\\IslandCommandCenter"'               '\\HyperIslandApp"' 3
Sub 'L"IslandFocusOverlay"'                'L"HyperIslandApp.FocusOverlay"' 3
Sub 'L"IslandGlassPrompt"'                 'L"HyperIslandApp.GlassPrompt"' 1

# sanity: nothing network- or Windhawk-lifecycle-related may survive
foreach ($bad in 'winhttp','wttr\.in','HttpGetUtf8','Wh_SetFunctionHook','WH_MOD_ID','PDISPATCHERQUEUECONTROLLER') {
  if ($text -match "(?i)$bad") { throw "Forbidden token survived: $bad" } }
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
[IO.File]::WriteAllText($Out, $text + "`n", (New-Object Text.UTF8Encoding($true)))
Write-Host "Wrote $Out ($((($text -split "`n").Count)) lines)"
