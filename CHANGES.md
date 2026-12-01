# CHANGES (original = HyperLand-v2.cpp 2.6.0, 9,652 lines). Original ==WindhawkMod== header, MIT notice and author lines (1-12) are retained.

## Local fixes during assembly (2026-11-30, Muse)
- `tools/apply-conversion.ps1`: the replacement comment for original line 10 originally read "no winhttp, avrt or pdh" — the word "winhttp" in the script's own inserted text tripped its final forbidden-token scan, so the script could never write its output. Reworded to "no networking libs, avrt or pdh" (same meaning, no forbidden token). No other wording changed.
- `tools/apply_conversion.py`: faithful Python port of the .ps1 (same line-number assertions, edits, rename counts and forbidden-token scan), used to produce `gen/HyperIslandApp.cpp` on a machine without PowerShell. Verified output: 9,394 lines, 0 forbidden tokens, diff vs upstream confined to the edits listed below (97.0% of upstream lines identical).
- `LICENSE` added at project root: standard MIT text, copyright Tanmay Tiwari. Note: the `LICENSE.txt` fetched next to the upstream source in `~/workspace/hyperland-app/upstream/` actually contains "404: Not Found" (a failed download), not license text — do not rely on it.

## Added files
hyper_shim.h, main.cpp, HyperIslandApp.rc/manifests/icon script, CMakeLists.txt, apply-conversion.ps1, sign.ps1, verify-offline.ps1.

## A. De-Windhawk
| Orig. lines | Change |
|---|---|
| 10 | `@compilerOptions` (-l flags incl. -lwinhttp/-lavrt/-lpdh) replaced by a pointer comment; libs now in CMake |
| 12 | conversion notice appended under the original header |
| 359 | mingw `#pragma comment(lib,"iphlpapi")` -> `#include "hyper_shim.h"` (Wh_Log x25, Wh_GetIntSetting x18, Wh_GetStringSetting x9 via GetStringSettingCopy, Wh_FreeStringSetting). Call sites untouched. |
| shim | settings.ini in %LOCALAPPDATA%\HyperIslandApp, UTF-8, created with the 27 header keys/defaults on first run; case-insensitive keys; bools accept true/false/1/0. Wh_Log -> OutputDebugString only. |

## B. Lifecycle
| 9495-9652 | Removed: Wh_ModInit (session-0 / argv / tool-mod branching, 9514-9583), EntryPoint_Hook (9509-9512), Wh_SetFunctionHook (9573), Wh_ModAfterInit launcher (9585-9637), Wh_ModSettingsChanged, Wh_ModUninit (ExitProcess). Added `HyperApp_FinalCleanup()`. |
| 9476-9492 | WhTool_ModInit/SettingsChanged/ModUninit kept as-is; `wWinMain` (main.cpp) calls them. |
| 9460 | Bug-hardening: StopThreads retries PostThreadMessage until the hook thread has a queue (Exit right after start would otherwise leave the LL hooks installed until process exit). |

## C. Renames
734 `Windhawk.IslandCommandCenter`->`HyperIslandApp`; 7477 `.Blur`->`HyperIslandApp.Blur`; 3563/3890/5551 data folder `IslandCommandCenter`->`HyperIslandApp`;
4616 IslandGlassPrompt->HyperIslandApp.GlassPrompt; 4930/4933/4953 IslandFocusOverlay->HyperIslandApp.FocusOverlay. Mutex `Local\HyperIslandApp.SingleInstance`; tray class `HyperIslandApp.Tray`.
Existing mod data is NOT migrated: copy %LOCALAPPDATA%\IslandCommandCenter\* by hand if wanted.

## Network removal
| 307 | `#include <winhttp.h>` removed |
| 1970-2007 | `HttpGetUtf8` deleted |
| 2009-2034 | CalendarThreadProc -> inert stub (no fetch; logs once if CalendarIcsUrl set). Calendar page = local tasks/expenses. |
| 2633-2682 | JsonStr + WeatherThreadProc (wttr.in) deleted; 9446 thread no longer created; WeatherFresh() stays false so every weather UI element is hidden |
| 10, 1951, 2601 | comments mentioning WinHTTP cleaned |
Settings keys CalendarIcsUrl, CalendarRefreshMinutes, WeatherCity, WeatherFahrenheit are kept (spec: keep every key) but ignored. ICS parser (794-1151) is now unused code, kept to keep the diff small.
Remaining *local* network-adjacent APIs, deliberately kept because they are features and open no connections: GetIfTable (NET meter), Windows.Networking.Connectivity profile query (Wi-Fi popups). Apps launched by the user (shell:AppsFolder, shelf files) are separate processes.

## MSVC fixes
Applied: (1) 363-372 mingw IAudioMeterInformation stub removed (SDK defines it); GUID via __uuidof. (2) 7747 `PDISPATCHERQUEUECONTROLLER*` (mingw name) -> `ABI::Windows::System::IDispatcherQueueController**`, `<windows.system.h>` before `<dispatcherqueue.h>` (311). (3) -l flags -> CMake libs, plus `dxguid` (d2d1effects.h CLSIDs). (4) /utf-8 (emoji/Unicode literals), /std:c++20, /permissive-. (5) boilerplate using `WINBOOL` and designated-init STARTUPINFO is gone with B.
Unverified (not compiled): hand-declared effect-interop interfaces and `winrt::impl::guid_v` specializations (420-506) are kept; if MSVC reports C2766, delete the matching specialization (the SDK/__uuidof already supplies it). If /permissive- complains, drop it.

## Third CI fix + minutes-saving workflow change (2026-12-01, after run #7)
Run #7 still hit RC2176 with the GDI+-drawn BMP DIBs, so the icon is no longer drawn at build time at all: make-icon.ps1 now just decodes embedded base64 bytes that were generated and validated entry-by-entry against the ICO spec offline (16/32/48 BMP DIB with doubled biHeight and zeroed AND mask, 256 PNG; round-trip decode verified byte-identical). Same -Out/-LogoPng interface, fully deterministic. Also added `windowsapp` to the link libraries as umbrella insurance for the C++/WinRT activation calls (RoGetActivationFactory and friends) ahead of the first link attempt — an API-vs-library audit of the generated source found no other missing import libraries (no dcomp/UIAutomation/version/comctl32/gdiplus usage; the one avrt mention is a comment). At the owner's request the Actions workflow now triggers on manual dispatch only (`workflow_dispatch`), so ordinary pushes no longer burn Actions minutes on his single account; builds are started deliberately from the Actions tab.

## Second CI build fix (2026-12-01, run #5)
Run #5 got past all C++ compilation (the hyperapp rename worked) and failed only in the resource compiler: `RC2176: old DIB in HyperIslandApp.ico`. make-icon.ps1 wrote PNG-compressed data for every ICO entry; RC accepts PNG only for the 256px entry and misreads PNG data in the 16/32/48 entries as an old-format DIB. Fix: sub-256 entries are now real BMP DIBs (BMP minus file header, biHeight doubled, zeroed AND mask appended); the 256 entry stays PNG.

## First CI build fix (2026-12-01, run #2)
The shim namespace was renamed `hyper` -> `hyperapp` (hyper_shim.h + main.cpp, 8 references). Reason: the Windows SDK headers typedef `hyper` as `__int64` (MIDL base type), so `namespace hyper` and every `hyper::` lookup misparsed — the whole C2144/C2039/C2660 cascade in main.cpp and hyper_shim.h traced back to that single collision at `namespace hyper` (hyper_shim.h line 20). Configure and the conversion step had already passed; the generated file compiled with only a C4244 warning.

## D/E/F. Shell, build, signing
Tray (Open settings file / Reload settings / Start with Windows [HKCU Run, off by default] / Exit), FindFirstChangeNotification + 250 ms debounce + timestamp compare on settings.ini, single-instance mutex, PerMonitorV2 manifest, VERSIONINFO, generated icon, CMake (/MT, /utf-8, Release), post-build networking-import check, sign.ps1 (non-exportable key, no password, timestamp).

## Optional: package identity (only if the notification listener is denied, see Test 2)
Build with `-DHYPER_SPARSE_IDENTITY=ON`. Create a staging dir containing AppxManifest.xml (Identity Name=HyperIslandApp, Publisher="CN=HyperIslandApp (self-signed)", uap10:AllowExternalContent, Application Executable=HyperIslandApp.exe uap10:TrustLevel=mediumIL uap10:RuntimeBehavior=win32App, rescap runFullTrust + uap3:Capability userNotificationListener) and logo.png. Then:
makeappx pack /d stage /p HyperIslandApp.msix /nv ; tools\sign.ps1 -File HyperIslandApp.msix ;
(admin) Import-Certificate <cer> -CertStoreLocation Cert:\LocalMachine\TrustedPeople ; Add-AppxPackage -Path HyperIslandApp.msix -ExternalLocation <exe folder>.
Untested.
