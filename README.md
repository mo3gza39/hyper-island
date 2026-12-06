# Flux Island

A Liquid Glass "Dynamic Island" for Windows: Windows notifications, media, volume and a swipeable
control center in a glassy pill at the top of the screen, with fluid spring motion and a Siri-style
light when it opens. Pages: Home (media, volume, brightness, shortcuts), Alerts (notification center),
Sound (per-app mixer), Calendar, Plan (tasks / expenses), Notes, Shelf, Wellness, Focus timer, Tools.

Based on **Hyper Island** by [Tanmay Tiwari](https://github.com/Tanmay-Tiwaricyber) (MIT — see
[LICENSE](LICENSE)). Full list of changes: [CHANGES.md](CHANGES.md).

## Using it
- Hover the pill to peek, click it to open the control center. Swipe sideways (drag, trackpad, or
  Shift+wheel) to change pages; drag up/down or use the wheel to scroll. Esc or a click outside closes it.
- Click the tray icon for **Settings** (position, glass blur, theme, size, font, opacity, animation,
  Siri glow, toggles, start with Windows). Everything is stored in
  `%LOCALAPPDATA%\FluxIsland\settings.ini` and applied instantly.

## Privacy
The app contains **no networking code**. Notification content stays in memory only; `Wh_Log` goes to the
debugger output only. A post-build check (`tools/verify-offline.ps1`) fails the build if the exe imports
any networking DLL.

## Build
Requirements: Windows, Visual Studio 2022 (MSVC x64), CMake 3.21+.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

Source layout: `src/flux_island.cpp` (the island: data threads, widgets, renderer, animation),
`src/main.cpp` (tray, settings window, `wWinMain`), `src/flux_shim.h` (settings.ini).
The icon is embedded in `res/make-icon.ps1`; regenerate it offline with `python3 tools/gen_icon.py`.

GitHub Actions: the `build` workflow runs on manual dispatch only (Actions tab), builds on
`windows-latest`, signs best-effort (repo secrets `SIGNING_PFX_BASE64` / `SIGNING_PFX_PASSWORD`, else a
self-signed certificate whose `.cer` is uploaded next to the exe) and uploads `FluxIsland.exe`.
