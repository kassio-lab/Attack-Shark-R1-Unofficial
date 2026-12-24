# Changelog

All notable changes to **Attack Shark R1 Unofficial** are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project uses [pre-release versioning](https://semver.org/) while it is
pre-1.0.

## [0.1.0-alpha.2] - 2026-12-24

### USB and battery fixes
- Request the actual HID report lengths from FA61 during snapshot, verification
  and recovery. Distinguish snapshot format failures from post-write read errors.
- Show timestamped wireless samples in the title bar tooltip and tray. Clear
  stale data on connection changes. USB alone no longer implies charging,
  and state `02` alone no longer implies 100%.
- Record the first observed wireless discharge step on the physical R1:
  `03 10 40 01 09` (level 9/10, 90%, charging flag clear). No discharge curve,
  charging transition or total autonomy is inferred from it.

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
- Protocol and UI suites add regressions for raw `0x05` preservation using the
  real captures from `docs/HARDWARE-VALIDATION.md`, including the Static
  `ff 00 00` bytes 6..8, and for async Apply editor locking and concurrent edits.
- Documentation now explains that the `0xA0` read handshake includes a
  `SET_FEATURE(0xA0)` preparation report (which does not change stored
  settings) followed by `GET_FEATURE` reads, and keeps the known limitations of
  polling, lighting, battery, sleep and wired mode explicit.
- The config-report decoder accepts every lighting mode the firmware can store
  (`0..6`), not just the four the UI exposes. The R1 can be left in `Static`
  (the mode the official software uses) or in a DPI-driven mode; both now decode
  instead of making a correct write look like a verification failure.
  Verification compares the raw firmware nibble.
- **Read from mouse** on the Performance page reads the current settings from
  the device through Report `0xA0` (`hardware::readSettings()`) into a
  `DeviceSnapshot` and fills the editor with them. `protocol::decodeDpi()` is
  the inverse of `encodeDpi()` over 310 distinct settings; the stored
  lighting nibble is reported separately when the UI has no entry for it.
- DPI inputs are snapped to distinct settings (50 DPI up to 10000,
  100 through 20000, then 200) via `core::snapDpiToSupportedGrid()`, which runs in
  `sanitized()`, the settings store, `encodeDpi()` and the DPI report flags.
  The `DpiSpinBox` snaps typed and stepped values, so the number displayed,
  the number persisted and the number written to the mouse are identical;
  `isProtocolValid()` rejects off-grid values and existing configurations are
  migrated when loaded.
- Non-Attack-Shark USB devices are refused before any USB call
  (`ApplyResult::UnsupportedDevice`, `-12`): `isAuthorizedDevice()` guards
  `applySettings`, `readBattery`, `readSettings`, `UsbSession::open` and the
  headless helper. `usb_access_stats` counters prove `libusb_open()` and
  `libusb_claim_interface()` are never reached for a foreign device; the guard
  was first validated with a real foreign mouse and is now covered
  deterministically by `r1.authorization` with simulated resolution/transport.
- Keyboard access: `Ctrl+Q` quits and `Escape` closes the window. A quit or
  window close during an Apply or a read is deferred until the operation ends
  and then completed, so the USB session is never orphaned.
- New `R1_ENABLE_HARDWARE_TESTS` option (default `OFF`): the physical hardware
  probe is no longer built or registered unless requested, so a plain `ctest`
  run never touches the user's mouse.
- New `R1_ENABLE_FAULT_INJECTION` option (default `OFF`) for the rollback hooks,
  refused at configure time in Release/MinSizeRel builds.
- Lighting modes and sleep values with no UI entry are preserved verbatim:
  `DeviceSettings` carries `preservedColorModeNibble` (firmware modes Static,
  StaticDpi, BreathingDpi) and `preservedSleepHalfMinutes` (odd half-minutes),
  both persisted by `SettingsStore`. Applying an unrelated setting or reopening
  the app sends the original bytes back; only an explicit user choice replaces
  them. The Deep Sleep control now covers the protocol's full `1..60` range.
- `MainWindow` takes an injectable `HardwareBackend` (apply, read, battery,
  discovery, preferred device and location resolver) so the UI tests run
  entirely against synthetic data. Every default CTest entry point also runs
  with `R1_TEST_DISABLE_HARDWARE=1`, which blocks libudev discovery, node
  resolution and `UsbSession::open()` before libusb can touch a real device.
- The headless helper's final device guard moved to `src/cli/cli_support.*`,
  so the CLI path and its messages (including `1d57:fa55`) are unit-tested
  directly rather than only through the executable.

### Changed
- Report `0x05` is now built from the raw snapshot read through Report `0xA0`
  before a write, instead of being reconstructed from guessed defaults. Only the
  documented lighting nibble, deep sleep, sleep half-minutes and key response
  change (with a recalculated checksum); bytes 6..8, low nibbles and trailing
  bytes stay verbatim. If the snapshot cannot be read, Apply fails with
  `ReadbackFailed` before sending any setting report.
- The GUI locks every editor while Apply is in flight and restores them on
  success, failure or rollback. A success no longer overwrites edits made during
  the operation.
- `r1.authorization` now runs deterministically without the global hardware gate
  using simulated device resolution and USB transport; `r1.isolation` tests the
  hardware gate separately. No authorization test skips itself or depends on a
  physical device.
- Settings Apply in the GUI runs on a background worker while the Apply buttons
  are disabled and a wait cursor is shown, so the longer ACK/read-back session
  does not freeze the window. The Apply path saves the applied settings only
  after a successful hardware apply and shows the specific failure otherwise.
  Closing the window, **OK** and **Cancel** no longer persist staged values:
  only `ApplyResult::Ok` (or a successful **Read from mouse**) updates both the
  editor's confirmed state and the stored configuration.
- Clicking a DPI stage now only selects it and shows a neutral hint; the
  `DPI: N` toast appears exclusively after an apply succeeded, and the active
  stage is written only by **Apply**.
- **Show All** is inspection only: entries that are not supported Attack Shark
  mice are suffixed `— unsupported`, the editor is read-only for them, and
  Apply/Read keep those paths closed.
- Muted secondary text now meets WCAG AA (≥ 4.5:1) on the card and window
  surfaces: `#9099a0` (unselected DPI stage labels, 5.64:1), `#8f979e`
  (lighting note, 5.52:1) and `#8e959b` (disabled/muted palette text, 5.39:1)
  replace `#7f868c`, `#6f767c` and `#767c82`.
- The interface font family is resolved at startup with `QFontInfo`, trying
  `Open Sans`, `Noto Sans`, `DejaVu Sans` and `Liberation Sans` before falling
  back to the platform default, instead of requesting a missing family by
  name; the application font, widget fonts and style sheets use the resolved
  family.
- The udev rule is installed under `<prefix>/lib/udev/rules.d` regardless of
  `CMAKE_INSTALL_LIBDIR`. Previously a distribution building with
  `-DCMAKE_INSTALL_LIBDIR=lib64` put the rule in `/usr/lib64/udev/rules.d`,
  where udev never reads it, leaving the mouse root-only.
- The CI `strict` job now builds with `BUILD_TESTING=ON` (so tests are compiled
  with `-Wall -Wextra -Werror` too) and runs `ctest`, and a new `sanitizers` job
  runs the default suite under ASan + UBSan.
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
- Reading an unrepresentable lighting mode used to flatten it to Disabled;
  applying another setting then wrote Disabled to the mouse. The raw nibble is
  now preserved through read, save, reopen/autostart and later Applies until
  the user explicitly picks a lighting mode.
- `decodeDpiReport()` now rejects `activeStage` outside `1..6` instead of
  passing it through, and `readSettings()` returns a typed failure with no
  partial snapshot, no silent fallback to stage 2 and no persistence when any
  report is malformed.
- Deep sleep values `41..60` and odd half-minute sleep values were silently
  clamped/truncated on read. The UI now exposes `1..60` deep sleep, the raw
  half-minute sleep value is preserved, and out-of-range protocol values are
  rejected by the decoder instead of being persisted.
- `decodePollingReport()` now requires the full 9-byte Report `0x06` with the
  documented zero tail bytes instead of accepting a truncated/short frame.
- The GUI now locks editors, device selection and Settings actions while a read
  is in flight, and distinguishes a busy device from a sleeping/unreachable one
  and from an invalid response.
- The CLI's "no device found" and "refusing to write" messages now list the
  legacy viable wired ID `1d57:fa55`; documentation marks that ID as recognized
  but never physically validated.
- The desktop workflow now also runs on branches matching `fix/**`.
- Off-grid DPI values were displayed but encoded as a different step: a request
  for `12001` was written as the `0x8e` register, which the firmware reports as
  `12100`, so the UI and the mouse disagreed. Values are snapped down to the
  sensor grid before display, storage and encoding.
- Changing a DPI stage, pressing **OK**/closing the window, or a failed Apply
  could persist values the mouse never accepted; the helper would then re-apply
  them on the next start. The editor now holds staged values and only
  `ApplyResult::Ok` (or a successful read) updates the stored configuration.
- A quit or window close during an Apply could destroy the window while the
  worker was still writing, leaving the mouse half-configured and the result
  unhandled. The request is deferred and completed after the operation.
- **Show All** could select a foreign mouse, and an Apply or battery poll would
  then detach that device's kernel driver. Every USB entry point now rejects a
  non-Attack-Shark device before opening it.
- A `lib64` distribution installed the udev rule where udev never looks, so the
  mouse stayed root-only.
- Secondary text below WCAG AA contrast could not be read comfortably on the
  dark surfaces; the three affected greys were replaced with compliant values.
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
- Added to `docs/HARDWARE-VALIDATION.md`: the DPI step grid and why the
  `12001` boundary run stored `12100`, the authorization evidence for a real
  foreign mouse, the **Read from mouse** path, the install matrix including
  `-DCMAKE_INSTALL_LIBDIR=lib64`, and the updated opt-in/fault-injection
  commands.
- Updated `docs/ARCHITECTURE.md` for the write/ACK/read-back flow, the
  background apply worker, the read-settings path, the authorization gate, the
  persistence contract, the three CI jobs and the udev destination.
- Updated `README.md` and `README.pt-BR.md` for the DPI grid, stage selection
  versus Apply, **Show All** as inspection only, **Read from mouse**, the
  apply-confirmed persistence rule, contrast/font fallback and the opt-in
  hardware tests.
- Updated `docs/HARDWARE-VALIDATION.md` with the completed wired FA61 session
  (16 changes and 16 restores, recovered preamble STALLs, independent-session
  read-back) and the first observed wireless battery level change to 90%.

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
