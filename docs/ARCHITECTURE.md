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
| `device_discovery.h/.cpp` | libudev enumeration of input nodes, Attack Shark VID/PID matching, name lookup, preferred wired-device selection and node-to-USB resolution. |
| `usb_transport.h/.cpp` | RAII libusb session: context, device handle, kernel-driver detach/reattach, interface claim, control transfers and interrupt reads. |
| `protocol.h/.cpp` | Pure report builders, the algorithmic DPI codec, battery-frame decoder, wireless write-ACK decoder, Report `0xA0` query handshake helpers, read-back decoders and protocol constants. No libusb/udev calls. |
| `mouse_controller.h/.cpp` | High-level operations: apply a `DeviceSettings` object with per-report wireless ACK handling and Report `0xA0` read-back verification, and read battery state from a device node. Serializes USB access with an in-process mutex and a per-device lock file in `$XDG_RUNTIME_DIR`, so the GUI and the headless helper cannot collide on the same interface. |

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
| `src/app/theme.*` | Fusion palette and Open Sans application font. |
| `src/app/single_instance.*` | QLocalServer/QLocalSocket activation channel. |
| `src/cli/apply_settings.cpp` | Headless helper that reads persisted settings and applies them to the preferred device. |

## Data flow

### Applying settings

1. `MainWindow` collects UI values into `core::DeviceSettings` and sanitizes them, then runs the apply on a background `QFutureWatcher` worker so the window remains responsive.
2. `hardware::applySettings()` resolves the input node to a USB bus/address with libudev.
3. `UsbSession` opens the device, claims interface 2 and detaches a kernel driver if necessary.
4. `protocol::buildSyncPreambleReport()`, `buildDpiReport()`, `buildConfigReport()` and `buildPollingReport()` create exact-length reports (`0x0C`, `0x04`, `0x05`, `0x06`).
5. The reports are written with libusb control transfers (`SET_FEATURE`, request `0x09`, type `0x21`). On wireless, each write must be followed by its Interrupt-IN ACK `03 10 50 <status> <id>`; a non-zero status is a rejection and a missing ACK is a timeout.

   On wired hardware (not available for testing here) the reference behavior is up to five attempts with a 200 ms settle delay after an accepted transfer.
6. The controller reads `0x06`, `0x05` and `0x04` back through the Report `0xA0` permission handshake and verifies the decoded values before returning `ApplyResult::Ok`. The session then releases the interface, reattaches the kernel driver if needed and closes libusb resources.

### Reading battery state

1. `hardware::readBattery()` resolves the input node.
2. Wired product IDs return an immediate charging state without a percentage.
3. Wireless devices are opened on interface 2 and polled on interrupt endpoint `0x83`.
4. `protocol::decodeBatteryFrame()` recognizes the documented R1/X6 and X11 frame formats. Invalid or unrelated frames are ignored.
5. The controller waits for the configured number of valid frames and returns the latest reading.

### Persistence

`SettingsStore` keeps the existing QSettings keys (`colorMode`, `pollingRate`, `angleSnap`, `rippleControl`, `sleepTime`, `deepSleepTime`, `keyRespTime`, `dpiValues`, `dpiActive`, `devicePath`, `allDevices`, `minimizeToTray`, `lastBatteryPercent`). Existing user configuration therefore remains readable after upgrading.

## Testing strategy

- `tests/protocol_tests.cpp` validates pure protocol encodings, the DPI codec, battery frame decoding, wireless ACK/query/read-back decoding and hardware-independent error paths.
- `tests/settings_tests.cpp` validates clamping/validation, built-in profiles, QSettings round trips and autostart creation.
- `tests/ui_tests.cpp` exercises the Qt Widgets presentation layer offscreen, including navigation, controls, staged settings, startup integration, responsive layout invariants, button caption widths, the empty device selector state and the asynchronous Apply contract (Apply buttons disabled while the worker runs, the window thread keeps processing events, and a failed apply does not persist settings).
- `tests/hardware_probe.cpp` uses the real libudev/libusb backends. It requires a physical Attack Shark mouse, exits with code 77 when none is present and supports a manual `--apply` write test; `--apply` succeeds only when every report is acknowledged and the Report `0xA0` read-back matches.

The hardware test does not mock USB traffic. Protocol-only tests exercise pure functions with byte buffers; they do not claim to validate real device communication.

## Packaging and installation

`CMakeLists.txt` installs two executables, the desktop entry, the application
icon and — for system-wide installs — a udev rule. The rule grants `uaccess` to
the active seat for the wireless (`1d57:fa60`), wired (`1d57:fa61`) and legacy
wired (`1d57:fa55`) product IDs, so the GUI can be launched without root. It is
installed only under system prefixes (`/usr` and `/usr/local`), because udev
does not read per-user directories; `R1_INSTALL_UDEV_RULES` overrides that
choice.

The icon is installed at `hicolor/512x512/apps`, matching the 512×512 source
file. A generated `uninstall` target removes exactly the files recorded in
CMake's `install_manifest.txt` and cleans up any directories left empty.
Distribution packagers can ignore it and use their own manifests.

## Continuous integration

`.github/workflows/build.yml` builds the project on Ubuntu 24.04 with Qt 6 in two
jobs: a normal Release build that runs `ctest`, and a second build with
`-Wall -Wextra` to catch regressions in the code this project controls. The
hardware probe skips automatically on CI runners because no Attack Shark device
is attached.
