# Changelog

All notable changes to **Attack Shark R1 Unofficial** are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project uses [pre-release versioning](https://semver.org/) while it is
pre-1.0.

## [Unreleased]

### Added
- Wireless feature writes now wait for the receiver's Interrupt-IN
  acknowledgment `03 10 50 <status> <id>` after every report, ignoring
  interleaved battery/event frames. A non-zero status is surfaced as a device
  rejection; a missing ACK is surfaced as a timeout instead of reporting
  success.
- Full settings updates include the Report `0x0C` profile-sync preamble before
  `0x04`, `0x05` and `0x06`.
- Post-write verification reads back `0x06`, `0x05` and `0x04` through the
  Report `0xA0` handshake and compares every encoded field with the requested
  settings; mismatches report a clear verification error.
- ACK timeout, device rejection, read-back failure and verification
  mismatch results have human-readable messages in the GUI and helper.
- Protocol unit tests cover ACK decoding, the `0xA0` query handshake, `0x0C`
  preamble construction and read-back decoders.
- The offscreen UI suite covers the asynchronous Apply contract: Apply buttons
  are disabled while the worker runs, the window thread keeps processing
  events, and a failed apply does not persist the attempted settings.
- The config-report decoder accepts every lighting mode the firmware can store
  (`0..6`), not just the four the UI exposes. The R1 can be left in `Static`
  (the mode the official software uses) or in a DPI-driven mode; both now decode
  instead of making a correct write look like a verification failure.
  Verification compares the raw firmware nibble.

### Changed
- Settings Apply in the GUI runs on a background worker while the Apply buttons
  are disabled and a wait cursor is shown, so the longer ACK/read-back session
  does not freeze the window. The Apply path saves the applied settings only
  after a successful hardware apply and shows the specific failure otherwise.
- Hardware validation now records firmware-confirmed reads for all four polling
  rates (125/250/500/1000 Hz), all four LED modes, and boundary DPI stages
  including the mid-range (`10100..12000`) and over-12k flags.
- The effective polling rate is now measured, not inferred: report counting on
  the receiver's `hidraw` node gave 1001/501/251/126 reports/s for
  1000/500/250/125 Hz. The measurement needs no root and no external analyser.
- The UI labels the lighting field "Stored lighting mode" and states that it has
  no visible effect on this R1 variant, instead of implying working LED control.
- `r1_hardware_probe --apply` now succeeds only when the receiver acknowledged
  every report and the Report `0xA0` read-back matched the saved settings.
- Updated `README.md` and `README.pt-BR.md` test descriptions for the
  verification path.

### Fixed
- A write session that fails after some reports were already accepted no
  longer leaves the mouse half-configured while reporting that nothing was
  applied. Observed on hardware: an apply interrupted by an ACK timeout had
  stored `0x04` and `0x05` but not `0x06`. `applySettings` now snapshots the
  exact setting-report bytes through `0xA0` before writing and, on any failure
  after a report was sent, resends them verbatim and re-reads to confirm.
  Verified on the physical mouse by injecting failures before reports 1, 2 and
  3: the firmware read-back after each run was byte-for-byte identical to the
  pre-session state. New `-10` RolledBack and `-11` RollbackFailed results have
  distinct messages, and a session that fails before the first write still
  reports the original error without claiming a rollback.
- The offscreen UI test could write to a physically connected mouse: the
  Settings-page check selected a real discovered device, and a later Apply test
  then used that real path. The Apply test now runs first, while the window still
  points at an intentionally nonexistent path, and asserts that the failure
  message names it — so the suite fails loudly instead of touching hardware.
  Verified by comparing the firmware state before and after three suite runs.
- DPI, Angle Snap and Ripple Control writes were lost on wireless hardware
  because the previous implementation closed the USB interface immediately
  after the last `SET_FEATURE` without waiting for its ACK; only reports whose
  ACKs happened to arrive during fixed delays took effect.
- The controller no longer relies on a fixed 300 ms spacing between reports or
  treats transfer submission alone as success.

### Documentation
- Rewrote `docs/HARDWARE-VALIDATION.md` with per-function status labels
  (`FUNCIONA`, `PARCIAL`, `NÃO FUNCIONA`, `NÃO VALIDADA`), the root-cause
  evidence, reproduced ACK/read-back logs and the remaining physical-effect
  checks. Corrected the earlier statement that the app never issues
  `GET_FEATURE` (it now does so through Report `0xA0`).
- Updated `docs/ARCHITECTURE.md` for the write/ACK/read-back flow and
  background apply worker.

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
