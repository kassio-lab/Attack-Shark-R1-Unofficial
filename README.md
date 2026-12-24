<p align="center">
  <img src="docs/art.jpeg" alt="Attack Shark R1 Unofficial — Linux configuration utility for the Attack Shark R1 gaming mouse" width="100%">
</p>

<p align="center">
  <strong>English</strong> · <a href="README.pt-BR.md">Português (Brasil)</a>
</p>

# Attack Shark R1 Unofficial

<p align="center">
  <a href="https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/actions/workflows/build.yml"><img src="https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/actions/workflows/build.yml/badge.svg" alt="Build and test"></a>
  <a href="https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/releases/tag/v0.1.0-alpha.2"><img src="https://img.shields.io/badge/version-0.1.0--alpha.2-orange" alt="Version 0.1.0-alpha.2"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT License"></a>
  <img src="https://img.shields.io/badge/platform-Linux-lightgrey" alt="Platform: Linux">
</p>

> A lightweight Linux configuration utility for the Attack Shark R1 gaming mouse.

**Attack Shark R1 Unofficial** is an independent desktop application for configuring and monitoring the Attack Shark R1 on Linux. It provides a dark, responsive Qt interface for device settings, DPI stages, power management, lighting, battery status and system integration, communicating directly with the mouse over USB.

The current codebase is an independent implementation organized around dedicated core, hardware, application and UI layers. Protocol behavior was validated against the physical device and informed by publicly available reverse-engineering documentation. See [docs/PROVENANCE.md](docs/PROVENANCE.md) for the full provenance audit and [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the module design.

> **Unofficial project.** This project is independent and community-driven. It is not affiliated with, endorsed by, sponsored by, or otherwise associated with Attack Shark, Guangzhou Shijunxingcheng Electronics Technology Co., Ltd., or PixArt Imaging Inc. Product names and trademarks belong to their respective owners.

## Features

### Device and battery
- Discovers Attack Shark devices by USB vendor ID (`0x1d57`), including wireless (`fa60`), wired (`fa61`) and the older wired ID (`fa55`).
- Prefers the wired interface when the cable is connected and offers manual device selection, refresh and **Show All**.
- Decodes Attack Shark R1/X6 battery frames (`03 10 40`, `03 10 60`) and the X11 frame format (`03 55 40 01`).
- The title bar and tray show the receiver's reported level. Hover for the frame and timestamp. Wireless samples refresh every 60 seconds. The R1 decoder maps each level to 10 percentage points; the actual discharge thresholds remain unknown.
- USB indicates a cable connection. The charge state and percentage are unavailable over the tested cable interface. A connection change clears the previous sample.

### Performance
- Polling rate: 125 Hz, 250 Hz, 500 Hz and 1000 Hz.
- Key response time: 4–50 ms in 2 ms steps.
- Angle Snap and Ripple Control toggles.
- Six editable stages with 310 distinct nominal DPI settings. Values round down in steps of 50 up to 10000, 100 through 20000 and 200 through 22000. Click a stage label to select it. Report bytes confirm the setting; absolute sensitivity requires a measured physical displacement.
- **Read from mouse** reads the current polling, DPI, power and lighting settings back from the device through the Report `0xA0` handshake and fills the editor with them. The handshake starts with a `SET_FEATURE(0xA0)` query-preparation report and then uses `GET_FEATURE`; it never writes or changes stored settings.

### Power and lighting
- Sleep timer (1–30 minutes) and deep sleep timer (1–60 minutes).
- Lighting-mode selector: Disabled, Breathing, Neon and Color Breathing.

> **Lighting is stored, not visible on every unit.** The firmware accepts and
> keeps the lighting mode, but the 2.4 GHz R1 tested for this project has no
> addressable LED — nothing changes on the mouse in any mode. The official R1
> software hides the feature for the same reason; addressable lighting belongs
> to the X11 family. The UI labels the field "Stored lighting mode" and says so.

### Settings and system integration
- Device selection, refresh and **Show All**. **Show All** is inspection only: devices that are not supported Attack Shark mice are listed with an `— unsupported` suffix and can neither be written to nor polled.
- Built-in profiles: **Default**, **Efficiency**, **Workstation** and **Performance**.
- **Minimize to System Tray** with Show/Hide and Quit actions.
- **Run at startup** through an XDG autostart entry.
- Staged settings with **Cancel** / **OK**.
- Single-instance behavior: launching the app again focuses the existing window.
- Headless helper `attackshark-r1-unofficial-apply` for re-applying saved settings without the GUI.
- Keyboard access: `Ctrl+Q` quits and `Escape` closes the window; quitting during an Apply or a read waits for the operation to finish.

### Interface
- Custom dark frameless window with a native title bar and edge/corner resizing.
- Three pages: **Performance**, **Power & LED** and **Settings**.
- Responsive layout scaling typography, icons, controls, cards, margins and spacing from compact windows (minimum 640×440) up to 4K/fullscreen. Vertical scrolling appears only when needed.
- Secondary text colours meet WCAG AA contrast (≥ 4.5:1) on the card and window backgrounds, and the interface font falls back from Open Sans to Noto Sans, DejaVu Sans or Liberation Sans when a family is not installed.
- English UI.

## Interface

<p align="center">
  <img src="docs/screenshots/performance.png" alt="Attack Shark R1 Unofficial Performance page at the 1336×754 reference size" width="100%">
</p>

<p align="center"><em>Performance page at the 1336×754 reference size.</em></p>

## Technologies

- **C++17**
- **Qt Widgets**, with Qt Network for single-instance IPC and Qt Concurrent for background battery reads
- **CMake** 3.16+
- **libudev** for input-device discovery
- **libusb-1.0** for USB control and interrupt transfers

## Requirements

- Linux desktop session (X11 or Wayland; tray integration requires a desktop environment with system-tray / StatusNotifier support).
- A C++17 compiler, CMake 3.16 or newer and `pkg-config`.
- Qt Widgets, Qt Network and Qt Concurrent development packages. The build files support Qt 5 and Qt 6; this branch is developed and validated with Qt 6.
- `libudev` and `libusb-1.0` development packages.
- Permission to access the mouse USB interface. The installer ships a udev rule (`packaging/99-attackshark-r1.rules`) that grants the active seat access through `uaccess`; see [USB permissions](#usb-permissions).

On Arch Linux / CachyOS, the packages used for development are:

```sh
sudo pacman -S --needed cmake base-devel pkg-config qt6-base libusb systemd-libs
```

On other distributions, install the equivalent Qt development packages, CMake, `pkg-config`, libudev and libusb-1.0 development packages.

## Installation

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
sudo cmake --install build
```

This installs:

- `attackshark-r1-unofficial` — GUI application
- `attackshark-r1-unofficial-apply` — headless settings helper
- `attackshark-r1-unofficial.desktop` — desktop entry
- `attackshark-r1-unofficial.png` — application icon
- `99-attackshark-r1.rules` — udev rule for non-root USB access

into `/usr/local` by default. The udev rule is only installed for system
prefixes (`/usr` and `/usr/local`, both of which udev reads); pass
`-DR1_INSTALL_UDEV_RULES=ON` to force it, or `=OFF` to skip it. It always lands
in `<prefix>/lib/udev/rules.d`, even when the distribution builds with
`-DCMAKE_INSTALL_LIBDIR=lib64` (udev never reads `lib64`). After installing
or removing the rule, reload udev:

```sh
sudo udevadm control --reload-rules
sudo udevadm trigger
```

For a per-user install that needs no root at all:

```sh
cmake -B build -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j$(nproc)
cmake --install build
```

This installs `~/.local/bin/attackshark-r1-unofficial` and its launcher entry
into `~/.local/share/applications`; the udev rule is skipped because udev does
not read per-user directories.

To remove the installed files again:

```sh
sudo cmake --build build --target uninstall
```

### USB permissions

The application talks to the mouse through libusb and needs write access to the
USB device node. `packaging/99-attackshark-r1.rules` grants that access to the
locally logged-in user with `TAG+="uaccess"` (rather than the broader
`MODE="0666"`), covering the wireless dongle (`1d57:fa60`), the wired cable
(`1d57:fa61`) and the older wired ID (`1d57:fa55`).

The rule is installed to `<prefix>/lib/udev/rules.d`. If you install to
`/usr/local`, the file lands in `/usr/local/lib/udev/rules.d`, which udev reads
natively. For a fully portable setup you can also copy it to
`/etc/udev/rules.d` and reload udev. The application does not need to run as
root once the rule is active; when started through `sudo`/`pkexec` it drops back
to the desktop user before opening the window.

## Usage

Launch **Attack Shark R1 Unofficial** from the application menu or run:

```sh
attackshark-r1-unofficial
```

- **Performance**: choose polling rate, key response time, Angle Snap, Ripple Control and DPI values. Clicking a DPI stage only selects it (the title bar shows a hint); press **Apply** to write the selection and the other values to the mouse. **Read from mouse** loads the current device settings into the editor without changing stored settings (its `0xA0` handshake sends a `SET_FEATURE` query preamble followed by `GET_FEATURE` reads).
- **Power & LED**: adjust sleep and deep sleep timers and select the LED mode. Press **Apply** to send them to the mouse.
- **Settings**: choose the device, optionally enable **Show All** (inspection only — non-Attack-Shark devices are marked `— unsupported` and cannot be written to), apply a profile, and toggle **Minimize to System Tray** or **Run at startup**. Use **Cancel** to discard staged changes or **OK** to save them. The profile **Apply** button applies the selected preset immediately.

At startup the GUI reads the mouse into the editor without saving that snapshot. An explicit **Read from mouse** also saves it locally. If the mouse changed since the last read, Apply stops before sending settings. A failed Apply leaves the saved settings intact. If rollback fails the mouse may have changed: stop writing and read its state before deciding how to recover.

Settings are stored with Qt `QSettings` in:

```text
~/.config/AttackSharkR1Unofficial/app.conf
```

When **Run at startup** is enabled, the app writes:

```text
~/.config/autostart/attackshark-r1-unofficial.desktop
```

To re-apply the saved settings without opening the GUI:

```sh
attackshark-r1-unofficial-apply
```

The helper writes the saved settings to the saved device path, or requires a single supported device if no path is saved. Use `--version` on either executable to print the revision supplied at build time (`-DR1_REVISION=...`) without accessing USB.

## Project structure

```text
.
├── src/
│   ├── app/              # Desktop session, theme and single-instance handling
│   ├── core/             # Settings model, profiles, persistence and system integration
│   ├── hardware/         # Device discovery, USB transport, protocol and controller
│   ├── ui/               # Main window, pages and custom-painted widgets
│   ├── cli/              # Headless settings helper
│   └── main.cpp          # GUI entry point
├── tests/                # Unit, UI and physical-hardware tests
├── docs/                 # Architecture, provenance, artwork and screenshots
├── assets/               # Qt resource assets
├── packaging/            # Desktop entry and icon
├── CMakeLists.txt
├── CONTRIBUTING.md
├── CHANGELOG.md
├── CODE_OF_CONDUCT.md
├── SECURITY.md
├── LICENSE
├── README.md
└── README.pt-BR.md
```

## Testing

The project includes automated tests that do not require hardware, plus an opt-in hardware probe.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```

- `r1.protocol` checks report encoding, all 310 distinct DPI settings, battery frames, ACKs, read-back and error paths.
- `r1.settings` validates clamping, profiles, QSettings persistence and autostart integration.
- `r1.authorization` runs without the global hardware gate and uses a simulated device resolver and USB transport to prove that non-Attack-Shark or unknown-product devices never reach `libusb_open()`, `libusb_claim_interface()` or the transport: the Apply, battery, read and direct-session paths all refuse them deterministically, with no physical device and no skipped branch. `r1.isolation` separately checks that the `R1_TEST_DISABLE_HARDWARE=1` gate blocks discovery, resolution and transport even when simulated seams are installed.
- `r1.ui` exercises the Qt interface offscreen, including controls, staged settings, the Apply persistence contract (only a confirmed apply is saved), editor locking during async Apply and preservation of edits made while it runs, stage selection without a write claim, **Show All** as inspection only, **Read from mouse**, contrast ratios, font fallback, shortcuts, deferred quit and responsive layout invariants.
- `r1.hardware.probe` uses the real libudev/libusb backends and is **opt-in** (`-DR1_ENABLE_HARDWARE_TESTS=ON`): it requires a physical Attack Shark mouse and a plain `ctest` run does not even build it.

To exercise the real write path manually:

```sh
cmake -B build-hw -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DR1_ENABLE_HARDWARE_TESTS=ON
cmake --build build-hw -j$(nproc)
./build-hw/tests/r1_hardware_probe --apply
```

This applies the currently saved settings to the detected device. `--apply` succeeds only when every write is acknowledged and the firmware read-back through Report `0xA0` matches the saved settings. The probe does not simulate USB communication; protocol-only tests operate on byte buffers and do not claim to represent a hardware session. The rollback test hook is likewise gated by `-DR1_ENABLE_FAULT_INJECTION=ON` and is refused at configure time for Release builds.

## Development status

**Pre-release / early development.** The current release is [`v0.1.0-alpha.2`](https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/releases/tag/v0.1.0-alpha.2), the second public pre-release of the independent implementation. Interfaces, protocol handling and behavior may still change before 1.0. Changes are tracked in [CHANGELOG.md](CHANGELOG.md).

## Known limitations

- Profiles can be applied, but cannot be saved, loaded or edited yet.
- Macro support is not implemented.
- Wired `1d57:fa61` passed physical Apply, read-back and restoration tests using 52/13-byte DPI/config queries (16 changes and 16 restores in the 2026-12-22 session). Legacy `fa55` remains untested.
- A timeout can mean sleep or loss of radio contact. The receiver has been observed at level 10/10 (100%) and level 9/10 (90%, frame `03 10 40 01 09`, charging flag clear) after days of use. Charging state, intermediate discharge thresholds, a battery curve and total autonomy remain unknown, and none is estimated. A previous sample is labelled with its time and the legacy `lastBatteryPercent` cache is never used as a live reading.
- Polling rates were measured only on the tested `1d57:fa60` 2.4 GHz receiver; short HID measurements were consistent with the four settings (about 1001/501/251/126 reports/s in one run, and 949.3 reports/s at 1000 Hz in another partial trace). Sustained 1000 Hz and other units/variants remain unverified.
- Absolute DPI/CPI sensitivity was not calibrated against measured physical displacement; the verified value is the setting encoded in the reports and read back from firmware.
- Ripple Control's specific smoothing effect was not isolated from Angle Snap, and click latency, Key Response and filter effects over the wired interface were not independently measured.
- The sleep timer's visible effect is unverified (the test unit showed no observable change before deep sleep); deep-sleep intervals above 40 minutes, charging transitions and the exact entry/deep-sleep timing remain partial.
- The stored lighting mode has no visible effect on the tested R1 unit (no addressable LED); lighting behavior on X11-family units is unverified.
- A receiver disconnect was observed after a 12100 DPI write; the reports were acknowledged but verification failed and rollback reported failure, after which the receiver re-enumerated. The cause is unknown. Rollback is tested with fault injection and simulated failures; a spontaneous physical rollback failure was not induced.
- Report `0x05` bytes with no documented semantics (including bytes 6..8 and low nibbles of some fields) are preserved from the raw snapshot and covered by unit tests against the documented captures, but their read/write equivalence has not been revalidated on physical hardware in this revision.
- The application UI is currently available in English only.
- No distribution packages (AUR, `.deb`, etc.) are provided yet; the repository does ship a udev rule for USB access.
- The project targets the Attack Shark R1. Some protocol paths also recognize X11/X6 battery frames and the older wired ID, but those devices are not the primary target and may have untested differences.
- CI runs the build and test suite on Ubuntu; hardware tests remain local and are opt-in. See [`.github/workflows/build.yml`](.github/workflows/build.yml).
- The MIT license covers the source code, documentation and original artwork in this repository. See [docs/PROVENANCE.md](docs/PROVENANCE.md) for the provenance audit.

## Roadmap

- Add saving/loading and editing of custom profiles.
- Evaluate macro support within the limits of the documented protocol.
- Provide distribution packaging for common distributions (Arch/AUR, Debian, Fedora).
- Expand validated hardware coverage across compatible Attack Shark models.

Roadmap items are intentions, not commitments or current features.

## Contributing

Contributions, bug reports and hardware test reports are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening an issue or pull request, and follow the [Code of Conduct](CODE_OF_CONDUCT.md).

For security issues, follow [SECURITY.md](SECURITY.md) instead of opening a public issue.

## Credits and references

- Protocol behavior was cross-checked against public reverse-engineering references:
  - [4mrco/attack-shark-r1-rs](https://github.com/4mrco/attack-shark-r1-rs)
  - [HarukaYamamoto0/attack-shark-x11-driver](https://github.com/HarukaYamamoto0/attack-shark-x11-driver/)
- File-by-file provenance is documented in [docs/PROVENANCE.md](docs/PROVENANCE.md), and the independent history is explained in [docs/HISTORY.md](docs/HISTORY.md).
- What was verified on physical hardware, and what remains pending, is recorded in [docs/HARDWARE-VALIDATION.md](docs/HARDWARE-VALIDATION.md).
- README hero artwork generated with Gemini and provided by the project maintainer.
- The current interface icons are custom-painted in `src/ui/widgets.cpp`.
- All bundled artwork is original to this project; see the provenance audit for details.

## License

The source code, documentation and image assets in this repository are released under the [MIT License](LICENSE).

The MIT license covers the source code, documentation and image assets in this repository. It does not claim ownership of third-party libraries (Qt, libudev, libusb) or of protocol facts referenced for hardware interoperability. See [NOTICE](NOTICE) for the exact scope, trademark and third-party research notes.
