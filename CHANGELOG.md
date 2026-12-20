# Changelog

All notable changes to **Attack Shark R1 Unofficial** are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project uses [pre-release versioning](https://semver.org/) while it is
pre-1.0.

## [0.1.0-alpha.1] - 2026-12-19

First public pre-release. This is an independent, MIT-licensed implementation;
see [docs/PROVENANCE.md](docs/PROVENANCE.md) and [docs/HISTORY.md](docs/HISTORY.md).

### Added
- Independent modular architecture under `src/core`, `src/hardware`, `src/app`,
  `src/ui` and `src/cli`.
- Three-page dark Qt 6 Widgets interface (Performance, Power & LED, Settings)
  built with custom-painted widgets.
- Responsive layout scaling typography, controls, cards, spacing and icons from
  compact windows (640×440 minimum) up to 4K/fullscreen, with vertical scrolling
  only when needed.
- DPI configuration with six editable stages (50–22000 DPI), active stage
  selection and on-screen DPI feedback.
- Polling rate (125/250/500/1000 Hz), key response time, Angle Snap and Ripple
  Control controls.
- Sleep and deep-sleep timers, LED modes (Disabled, Breathing, Neon,
  Color Breathing) and wired charging detection.
- R1/X6 battery frame decoding (`03 10 40`, `03 10 60`) alongside the X11
  battery frame format (`03 55 40 01`), with background refresh every 60 seconds.
- Device discovery for Attack Shark USB IDs (`1d57:fa55`, `fa60`, `fa61`),
  wired-interface preference, manual refresh, device selection and **Show All**.
- Built-in profiles (**Default**, **Efficiency**, **Workstation**,
  **Performance**) with Apply support.
- Minimize-to-system-tray support, run-at-startup XDG autostart entry and
  single-instance behavior through local IPC.
- Staged settings form with **Cancel** / **OK**.
- Headless `attackshark-r1-unofficial-apply` helper to re-apply saved settings.
- Protocol, settings, offscreen UI and physical-hardware probes under `tests/`.
- Original vector artwork (`assets/mouse-2.svg`, `assets/app-icon.svg`) and the
  rendered device illustration, application icon and package icon.
- udev rule (`packaging/99-attackshark-r1.rules`) granting `uaccess` to the
  active seat for the supported USB IDs.
- Generated `uninstall` build target that removes installed files and any
  directories left empty.
- GitHub Actions workflow building and testing on Ubuntu, plus a
  warnings-as-errors build.
- Bilingual documentation (English and Brazilian Portuguese), project notice,
  provenance audit, history rationale and hardware validation notes.

### Changed
- Replaced the generated DPI lookup table with an independently derived
  algorithmic DPI codec that matches the historical device behaviour for every
  value from 0 to 22500 DPI.
- Correct wired report lengths and retry handling for STALLed `SET_REPORT`
  requests.
- Honor color mode, sleep timers and power settings in the `0x05` report
  encoding.
- Handle wired and wireless device IDs consistently (`fa60`, `fa61`, `fa55`).
- Preserve the last known battery reading across temporary background read
  failures.

### Fixed
- Show human-readable error descriptions instead of numeric result codes when
  applying settings or a profile fails.
- Keep the window responsive during a battery refresh: a new request no longer
  blocks the UI thread waiting for the previous worker read to finish.
- Serialize USB access inside the process and across processes. The GUI's
  background battery read could overlap an Apply click or the headless helper
  and make the second caller fail with "USB transfer failed"; the write now
  waits briefly for the read, and a genuinely busy device reports a clear
  "Device busy" message instead.
- Do not clip button captions (for example "Cancel") at fixed responsive
  widths; buttons now never shrink below the width of their label.
- Fall back to `/dev/input/event*` nodes tagged `ID_INPUT_MOUSE` when the
  kernel exposes no `/dev/input/mouse*` node.
- Show a wait cursor while an Apply is in flight, so a click that takes a few
  hundred milliseconds does not look ignored.
- Explain an empty device selector ("No Attack Shark device found") instead of
  rendering an unexplained blank field when no mouse is connected.
- Leave no empty directories behind on `uninstall`: the target now also prunes
  empty parents such as `share/icons/hicolor/512x512`, while still preserving
  any directory that contains files from another package.

### Documentation
- Retract the earlier claim that reading feature report `0x04` back proved
  device-side storage. Measurements show `GET_FEATURE` returns an echo of the
  last `SET` on a shared buffer (three never-written report IDs returned the
  same bytes), so it cannot confirm stored configuration. Writes are confirmed
  accepted only; device-side persistence is listed as pending and manual test
  procedures were added for polling rate, Angle Snap, Ripple Control, LED
  modes, battery discharge and radio loss.

### Known limitations
- Profiles can be applied but cannot be saved, loaded or edited yet.
- Macro support is not implemented.
- Battery telemetry depends on receiver frames; while the mouse is asleep or
  idle, the title bar may report **Battery Info unavailable** until a valid
  frame is received.
- Wired mode does not report a battery percentage; the UI shows
  **Charging via USB** and keeps the last known percentage in the tooltip.
- The interface is available in English only.
- No distribution packages are provided yet.
