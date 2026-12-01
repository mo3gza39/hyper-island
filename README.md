# HyperIslandApp

A standalone Windows app converted from **Hyper Island 2.6.0**, a Windhawk mod by
[Tanmay Tiwari](https://github.com/Tanmay-Tiwaricyber) (MIT — see [LICENSE](LICENSE)).
It shows Windows notifications as a glassy, iOS-style "Dynamic Island" overlay
(Liquid Glass look, spring motion), with swipeable pages, a full-screen focus
timer, a per-app volume mixer, media controls, clipboard history, and local
tasks/expenses.

The conversion is a hosting change only: the original C++ rendering and
notification code is kept as-is; the Windhawk host (entry-point hook, injected
settings) is replaced by a small shim (`src/hyper_shim.h`, settings in
`%LOCALAPPDATA%\HyperIslandApp\settings.ini`) and a normal `wWinMain` host
(`src/main.cpp`: single instance, tray icon, settings auto-reload, clean exit).

## Privacy

This build contains **no networking code at all**:

- The original's only network paths (`HttpGetUtf8` over WinHTTP — the wttr.in
  weather fetch and the ICS calendar fetch) were removed. The calendar page
  shows local tasks/expenses only, and the weather UI stays hidden.
- Notification content lives in memory only and is never written to disk.
  `Wh_Log` goes to the debugger output only.
- A post-build check (`tools/verify-offline.ps1`) fails the build if the exe
  imports any networking DLL.

Full list of every change vs the upstream source: [CHANGES.md](CHANGES.md).

## Build

Requirements: Windows, Visual Studio 2022 (MSVC x64), CMake 3.21+.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

The build first runs `tools/apply-conversion.ps1`, which turns the untouched
upstream source (`upstream/HyperLand-v2.cpp`) into `build/gen/HyperIslandApp.cpp`
with line-number assertions, so any upstream change fails loudly instead of
silently producing a wrong file. (`tools/apply_conversion.py` is an equivalent
Python port for machines without PowerShell.)

Settings: click the tray icon to open the settings window (Position, Glass blur / isolation, Theme, Size, Font, Opacity, toggles), or edit
`%LOCALAPPDATA%\HyperIslandApp\settings.ini` (extra keys such as `FontFamily`).

Signing: the workflow signs the exe best-effort. Add repo secrets `SIGNING_PFX_BASE64` (+ `SIGNING_PFX_PASSWORD`)
to use your own certificate; without them a self-signed one is used (the `.cer` is uploaded next to the exe).

GitHub Actions: the `build` workflow builds on `windows-latest` and uploads
`HyperIslandApp.exe` as an artifact.

## Status

Converted and source-verified (zero forbidden network/Windhawk tokens, diff vs
upstream confined to the documented edits). The app name is a placeholder —
"Hyper Island" vs "Sarab Island" is still to be decided.

## Credit

Original work: Hyper Island / HyperLand v2.6.0 © Tanmay Tiwari, MIT License.
This repository contains a modified derivative; the original license notice is
retained in [LICENSE](LICENSE) and in the converted source header.
