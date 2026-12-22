# Architecture

The current implementation is organized by responsibility rather than by historical file layout. The Qt Widgets interface is a thin presentation layer; hardware access, protocol encoding and application state are separate and independently testable.

## Layers

```text
┌──────────────────────────────────────────────────────────────┐
│ src/ui                                                       │
│ MainWindow, pages, custom-painted widgets, responsive theme  │
└──────────────────────────────┬───────────────────────────────┘
                               │
┌──────────────────────────────▼───────────────────────────────┐
│ src/core                                                     │
│ DeviceSettings, validation, profiles, QSettings persistence, │
│ autostart/system integration                                 │
└──────────────────────────────┬───────────────────────────────┘
                               │
┌──────────────────────────────▼───────────────────────────────┐
│ src/hardware                                                 │
│ MouseController, device discovery, USB transport, protocol   │
└──────────────────────────────┬───────────────────────────────┘
                               │
                 libudev        │        libusb-1.0
                 input nodes    │        USB control/interrupt transfers
```

## Modules

### `src/core`

| File | Responsibility |
| --- | --- |
| `device_settings.h/.cpp` | Data model for all device settings, range clamping and protocol validation. |
| `profile_catalog.h/.cpp` | Built-in profile definitions and profile overlay logic. DPI stages are preserved when a profile is applied. |
| `settings_store.h/.cpp` | Qt `QSettings` persistence using the existing organization, file and key names for upgrade compatibility. |
| `system_integration.h/.cpp` | XDG autostart entry path and creation/removal. |

### `src/hardware`

| File | Responsibility |
| --- | --- |
| `device_discovery.h/.cpp` | libudev enumeration of input nodes, Attack Shark VID/PID matching, name lookup, preferred wired-device selection and node-to-USB resolution. Also the single authorization gate (`isAuthorizedDevice`): discovery filters on it, and every path that would open a USB device checks it first. |
| `usb_transport.h/.cpp` | RAII libusb session: context, device handle, kernel-driver detach/reattach, interface claim, control transfers and interrupt reads. Refuses a descriptor whose VID/PID is not an Attack Shark product before `libusb_open()`. |
| `usb_access_stats.h/.cpp` | Atomic counters incremented at the two points where a foreign device would be opened or claimed, so tests can assert those points were never reached. |
| `protocol.h/.cpp` | Pure report builders, the DPI codec (310 distinct settings), battery-frame decoder, wireless write-ACK decoder, Report `0xA0` query handshake helpers, read-back decoders and protocol constants. No libusb/udev calls. |
| `mouse_controller.h/.cpp` | High-level operations: apply a `DeviceSettings` object with per-report wireless ACK handling and Report `0xA0` read-back verification, read the current settings into a `DeviceSnapshot`, and read battery state. Serializes USB access with an in-process mutex and a per-device lock file in `$XDG_RUNTIME_DIR`, so the GUI and the headless helper cannot collide on the same interface. |

### `src/ui`

| File | Responsibility |
| --- | --- |
| `main_window.h/.cpp` | Main window, page construction, navigation, background battery/apply orchestration, device/profile settings UI, tray behavior and responsive layout. |
| `widgets.h/.cpp` | Custom-painted controls, theme metrics, title bar, cards, sliders, toggles, combo boxes and DPI rows. |

### `src/app` and entry points

| File | Responsibility |
| --- | --- |
| `src/main.cpp` | GUI entry point and single-instance coordination. |
| `src/app/desktop_session.*` | Root-to-desktop-user environment adoption and privilege drop when launched via pkexec/sudo. |
| `src/app/theme.*` | Fusion palette and interface font. The font family is resolved at runtime (Open Sans, Noto Sans, DejaVu Sans, Liberation Sans, then the platform default) instead of being requested by name. |
| `src/app/single_instance.*` | QLocalServer/QLocalSocket activation channel. |
| `src/cli/apply_settings.cpp` | Headless helper that reads persisted settings and applies them to the preferred device. |

## Data flow

### Applying settings

1. `MainWindow` collects UI values into `core::DeviceSettings` and sanitizes them, then runs the apply on a background `QFutureWatcher` worker so the window remains responsive.
2. `hardware::applySettings()` resolves the input node to a USB bus/address with libudev.
3. `UsbSession` opens the device, claims interface 2 and detaches a kernel driver if necessary.
4. Before writing, the controller snapshots raw `0x06`, `0x05` and `0x04` through the `0xA0` handshake. A missing or invalid snapshot stops Apply before any setting report. GUI writes also compare the snapshot to the editor's last known device state under the session lock. A mismatch returns `DeviceStateChanged`.
5. `protocol::buildSyncPreambleReport()`, `buildDpiReport()`, `buildConfigReportFromRaw()` and `buildPollingReport()` create exact-length reports (`0x0C`, `0x04`, `0x05`, `0x06`). Report `0x05` is built from the raw snapshot so only documented fields (lighting nibble, deep sleep, sleep half-minutes and key response) change and the checksum is recalculated; bytes whose semantics are undocumented, including bytes 6..8, stay verbatim instead of being guessed.
6. The reports are written with libusb control transfers (`SET_FEATURE`, request `0x09`, type `0x21`). On wireless, each write must be followed by its Interrupt-IN ACK `03 10 50 <status> <id>`; a non-zero status is a rejection and a missing ACK is a timeout.

   Wired writes use up to five attempts with a 200 ms settle delay after an accepted transfer. On FA61, the `0xA0` preparation length is echoed in the reply header. Request 52/13 bytes from the first attempt for `0x04`/`0x05`, including verification and rollback. FA55 retains its legacy sequence.
7. The controller reads `0x06`, `0x05` and `0x04` back through the Report `0xA0` permission handshake and verifies the decoded values before returning `ApplyResult::Ok`. It preserves the captured unused fields and colour table of `0x04` and compares the complete `0x04` and `0x05` bytes. A failed rollback leaves the state uncertain. Re-read before recovery.

### Reading settings from the mouse

1. Startup, a device switch and **Read from mouse** run `hardware::readSettings()` on a background worker, mutually exclusive with Apply. Automatic reads only update the in-memory editor and Cancel target. An explicit read also updates saved settings.
2. The device is authorized and resolved exactly as for a write; the cross-process lock is acquired non-blocking, and a busy device returns `ReadStatus::Busy` rather than blocking the UI. An unreachable/sleeping device or a failed transfer is reported separately from a malformed response (`InvalidResponse`).
3. Reports `0x06`, `0x05` and `0x04` are read through the Report `0xA0` handshake and decoded into a `DeviceSnapshot`. `decodeDpi()` is the inverse of `encodeDpi()` and resolves the ten registers shared by two high-range values to the lower value. `activeStage` must be `1..6`; a malformed report rejects the whole snapshot (no partial result and no fallback stage).
4. The `0xA0` handshake sends a `SET_FEATURE(0xA0)` query-preparation report and then `GET_FEATURE(0xA0)` plus `GET_FEATURE(target)`. That `SET_FEATURE` is part of the read mechanism and does not write or change stored configuration; no setting report is sent. On success the editor and the stored preferences move to the snapshot; on failure neither changes. Raw firmware values with no UI entry (lighting modes Static/StaticDpi/BreathingDpi and odd half-minute sleep values) are kept in `preservedColorModeNibble` / `preservedSleepHalfMinutes` so later Applies of unrelated settings send them back unchanged until the user makes an explicit choice (Report `0x05` itself is built from the raw snapshot, preserving its non-semantic bytes).

### Reading battery state

1. `hardware::readBattery()` resolves the input node.
2. Wired IDs indicate USB connectivity only. Charge state and percentage are unknown.
3. Wireless devices are opened on interface 2 and polled on interrupt endpoint `0x83`.
4. `protocol::decodeBatteryFrame()` recognizes the documented R1/X6 and X11 frame formats. Invalid or unrelated frames are ignored.
5. Up to 16 interrupt reads (500 ms each) collect up to two valid frames. A matching level-only frame cannot erase charge information in the same acquisition. A pending writer has priority.
6. The GUI checks node, PID, bus and address every two seconds. New connections invalidate the sample and trigger a fresh snapshot. The title and tray use the sample time and bytes. `lastBatteryPercent` has no timestamp or identity and is never a display source.

### Persistence

`SettingsStore` keeps the existing QSettings keys (`colorMode`, `pollingRate`, `angleSnap`, `rippleControl`, `sleepTime`, `deepSleepTime`, `keyRespTime`, `dpiValues`, `dpiActive`, `devicePath`, `allDevices`, `minimizeToTray`, `lastBatteryPercent`) and adds `preservedColorModeNibble` / `preservedSleepHalfMinutes` for raw firmware values with no UI entry. Existing user configuration therefore remains readable after upgrading.

The GUI keeps two values apart: `m_appliedSettings` is what the device last confirmed (or what was just read from it), and the editors hold staged values. Staged values are written to the store **only** when `ApplyResult::Ok` comes back, by `onApplyFinished`; `closeEvent`, **OK** and **Cancel** never persist a staged value. Closing the window while an Apply or a read is in flight is deferred until the operation finishes. DPI values from an older configuration are snapped to the sensor grid when they are loaded.

## Testing strategy

- `tests/protocol_tests.cpp` validates pure protocol encodings, the DPI codec and its exhaustive grid snapping/round trip, battery frame decoding, wireless ACK/query/read-back decoding, hardware-independent error paths and raw `0x05` preservation against the real captures documented in `HARDWARE-VALIDATION.md`.
- `tests/settings_tests.cpp` validates clamping/validation, preserved raw lighting/sleep values, built-in profiles, QSettings round trips, migration of off-grid stored DPI values and autostart creation.
- `tests/authorization_tests.cpp` exercises the VID/PID authorization table, the headless helper's final guard and user-facing messages, and uses simulated device resolution and transport without the global hardware gate to prove a foreign or unknown-product device is refused with zero transport calls and zero `libusb_open()`/`libusb_claim_interface()` counters. It needs no physical device and has no skipped branch.
- `tests/isolation_tests.cpp` separately verifies the hardware-isolation gate: with `R1_TEST_DISABLE_HARDWARE=1`, discovery, node resolution and direct transport opening are refused even when simulated authorized seams are installed.
- `tests/ui_tests.cpp` exercises the Qt Widgets presentation layer offscreen with a synthetic `MainWindow::HardwareBackend` (battery, discovery, preferred device, location resolver, read and apply are all injected, so no test depends on `/dev/input` or libusb). It covers navigation, controls, staged settings, preserved lighting/sleep values across save/reopen/autostart, startup integration, responsive layout invariants, button caption widths, the empty device selector state, the asynchronous Apply contract (editors and Apply buttons disabled while the worker runs, the window thread keeps processing events, controls restored on success/failure/rollback, edits made during Apply are not discarded, and a failed apply does not persist settings), stage selection without a write claim, **Show All** as inspection only, **Read from mouse** (success and failure statuses), read-time editor/device locking, contrast ratios, font fallback, `Ctrl+Q`/`Escape` and deferred quit. It also verifies that Settings→OK and every other UI path leave `usb_stats` open/claim counters at zero.
- `tests/hardware_probe.cpp` uses the real libudev/libusb backends. It requires a physical Attack Shark mouse, exits with code 77 when none is present and supports a manual `--apply` write test; `--apply` succeeds only when every report is acknowledged and the Report `0xA0` read-back matches. It is opt-in through `-DR1_ENABLE_HARDWARE_TESTS=ON`, so a plain `ctest` run never builds or executes it.

The rollback path is exercised on hardware through a test-only hook compiled with
`-DR1_ENABLE_FAULT_INJECTION=ON`; the option is refused at configure time in
Release/MinSizeRel builds, so a shipped binary cannot contain it.

The hardware test does not mock USB traffic. Protocol-only tests exercise pure functions with byte buffers; they do not claim to validate real device communication.

## Packaging and installation

`CMakeLists.txt` installs two executables, the desktop entry, the application
icon and — for system-wide installs — a udev rule. The rule grants `uaccess` to
the active seat for the wireless (`1d57:fa60`), wired (`1d57:fa61`) and legacy
wired (`1d57:fa55`) product IDs, so the GUI can be launched without root. It is
installed only under system prefixes (`/usr` and `/usr/local`), because udev
does not read per-user directories; `R1_INSTALL_UDEV_RULES` overrides that
choice. Its destination is `R1_UDEV_RULES_DIR` (`lib/udev/rules.d` by default)
and deliberately does not follow `CMAKE_INSTALL_LIBDIR`, since udev never reads
`<prefix>/lib64`.

The icon is installed at `hicolor/512x512/apps`, matching the 512×512 source
file. A generated `uninstall` target removes exactly the files recorded in
CMake's `install_manifest.txt` and cleans up any directories left empty.
Distribution packagers can ignore it and use their own manifests.

## Continuous integration

`.github/workflows/build.yml` builds the project on Ubuntu 24.04 with Qt 6 in
three jobs:

1. `build` — Release build with `BUILD_TESTING=ON`, running the default `ctest`
   suite.
2. `strict` — Debug build with `BUILD_TESTING=ON` and
   `-Wall -Wextra -Werror`, then `ctest --no-tests=error`, so the test sources
   are compiled under the same warning policy as the application.
3. `sanitizers` — Debug build with AddressSanitizer and UndefinedBehaviorSanitizer
   (`detect_leaks=0`, `halt_on_error=1`) running the default suite.

The hardware probe is opt-in and therefore never built on CI, and the default
suite never touches a physical device.
