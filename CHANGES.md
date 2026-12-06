# CHANGES

Flux Island is derived from **Hyper Island / HyperLand 2.6.0** by Tanmay Tiwari (MIT). The original
copyright and license notice are kept in `LICENSE` and at the top of `src/flux_island.cpp`.

## 3.0.0 — Flux Island (2026-12-06)

### Name, icon
- Renamed to **Flux Island** everywhere: exe `FluxIsland.exe`, window/tray/mutex names, settings window,
  version info (3.0.0), manifests, signing scripts, CI artifact.
- Data folder is now `%LOCALAPPDATA%\FluxIsland`. On first run the old `%LOCALAPPDATA%\HyperIslandApp`
  folder (settings, tasks, notes, shelf, study history...) is moved over automatically.
- New icon (`tools/gen_icon.py`, Pillow + numpy, offline): iOS-style squircle tile with a black glass
  island capsule whose rim glows in the Siri gradient, plus a Siri orb. Same RC-safe ICO layout
  (16/32/48 BMP DIB, 256 PNG), embedded in `res/make-icon.ps1`.

### Animation (rebuilt)
- **Hitch on open/close fixed at the root.** The overlay window was resized with `SetWindowPos` at the
  start and at the end of every morph, separately from `UpdateLayeredWindow`, so for one frame the old
  bitmap showed at the new size/position. The window is now a fixed-size *stage* (largest panel +
  overshoot + glow margin) that never moves during an animation; position and size go through one atomic
  `UpdateLayeredWindowIndirect`. The blur companion window covers the same stage, so only its clip
  animates — the blur can no longer lag behind the panel as a ghost rectangle.
- Only the changed area is redrawn and presented (dirty rect = last + current panel footprint), so the
  big stage costs no more than the old small window.
- **Exact springs.** `SpringValue` now uses the closed-form damped-oscillator solution instead of Euler
  steps: identical motion at any frame rate, no lurch after a long frame. SwiftUI-style recipes
  (`response`, `dampingFraction`), shared by width and height so the shape keeps its proportions:
  startup bloom 0.62 s / 0.70, open 0.50 s / 0.76, hover peek 0.42 s / 0.82, close 0.34 s / 0.96.
- **Siri-style opening.** The island starts as a small bead and blooms open; startup and every open of the
  control center show an animated Siri light — a blue / violet / pink / orange rim sweeping around the
  panel with a soft outer bloom — that flares and fades out. New setting `SiriGlow` (Settings window:
  "Siri-style glow when opening").
- **Cross-fade instead of a cut.** On a state change the old content fades out (0.16 s) while the new
  content fades in and scales up from 94% as the panel reaches its size; the fade follows the slower of
  the two axes, so content never shows clipped in a still-small panel.
- Every animation starts with a 1/60 s step (the first frame after an idle sleep no longer jumps).
- Idle loop wakes on any message (click, wheel, data) and polls the cursor at ~30 Hz near the island, so
  hover-expand and click-open react immediately (was up to 250 ms late).

### Notifications panel
- New cards: colored app badge with the app's initial, app name + relative time ("now", "5m ago",
  "Yesterday"), title, and up to two lines of body text with an ellipsis (nothing spills out of the card).
  Hovering shows a close button in place of the time; clicking a card opens the app and closes the panel.
- Header with a count chip and a "Clear all" button; friendlier empty state.
- Shortcuts grid (was 5 small tiles): 8 round buttons — Lock, Screenshot, Mic (red when muted),
  Clipboard history (Win+V), Files, Task Manager, Windows notification center, Settings. Launching a
  shortcut closes the panel.
- Esc closes the open panel (the key is not swallowed).

### Swipe recognition
- Press-and-drag picks its axis after a 6 px slop: sideways = page swipe, up/down = drag-scroll of the
  page (with rubber-band and fling). The pressed card/button gets a Cancel, so a drag never fires a click.
- Page landing like iOS: at most one page per gesture, chosen by flick speed or by dragging a quarter of
  the page; the release speed is carried into the settle spring. A pointer that paused before release
  no longer flings with a stale speed.
- Trackpad two-finger swipes follow the fingers and snap with the same rule (the old snap only looked at
  the last tiny wheel delta, so short swipes bounced back). Whole mouse-wheel notches (Shift+wheel, tilt
  wheel) step exactly one page.

### Code cleanup (duplication / dead code removed)
- The build no longer regenerates the source from the upstream file with line-number patches. The
  converted, edited source is now plain `src/flux_island.cpp`; `upstream/`, `tools/apply-conversion.ps1`
  and its Python twin `tools/apply_conversion.py` (two copies of the same logic) are gone (still in git
  history).
- Removed dead code: the iCalendar parser (~600 lines, never fed in this offline build), the calendar
  feed thread, all weather state/UI, the "Up next" block that could never show, and the obsolete
  settings keys `CalendarIcsUrl`, `CalendarRefreshMinutes`, `WeatherCity`, `WeatherFahrenheit`.
- One data-folder helper (`flux::DataFile`) instead of three copies of the `%LOCALAPPDATA%` path code.
- One worker-thread table drives both start and stop (was three hand-kept lists).
- Collapsed pill: one layout function shared by measuring and painting (was computed twice).
- `tools/sign.ps1` handles both local and CI signing (was two scripts with the same signtool/cert logic).
- Shim renamed `hyper_shim.h` -> `flux_shim.h`, namespace `hyperapp` -> `flux`; entry points
  `Flux_Start / Flux_ReloadSettings / Flux_Stop`.

## Earlier history (HyperIslandApp 2.6.x, condensed)
- Standalone conversion of the Windhawk mod: Windhawk host replaced by `wWinMain` (single instance, tray,
  settings window, settings.ini auto-reload, clean exit); settings via `settings.ini`.
- All networking removed (WinHTTP weather + ICS fetch); a post-build check (`tools/verify-offline.ps1`)
  fails the build if the exe imports a networking DLL. Local-only APIs kept: interface counters (NET
  meter) and the Wi-Fi profile query.
- MSVC fixes (SDK-defined `IAudioMeterInformation`, `IDispatcherQueueController**`, `/utf-8`, C++20),
  RC2176 icon fix (BMP DIB entries below 256 px), `hyper` typedef collision fix.
- Settings window (position, glass blur presets, theme, size, font, opacity, toggles, start with
  Windows, signature info), CI signing, manual-only Actions workflow.

## Optional: package identity (only if the notification listener is denied)
Build with `-DFLUX_SPARSE_IDENTITY=ON`. Create a staging dir containing AppxManifest.xml (Identity
Name=FluxIsland, Publisher="CN=FluxIsland (self-signed)", uap10:AllowExternalContent, Application
Executable=FluxIsland.exe uap10:TrustLevel=mediumIL uap10:RuntimeBehavior=win32App, rescap runFullTrust +
uap3:Capability userNotificationListener) and logo.png. Then:
makeappx pack /d stage /p FluxIsland.msix /nv ; tools\sign.ps1 -File FluxIsland.msix ;
(admin) Import-Certificate <cer> -CertStoreLocation Cert:\LocalMachine\TrustedPeople ;
Add-AppxPackage -Path FluxIsland.msix -ExternalLocation <exe folder>. Untested.
