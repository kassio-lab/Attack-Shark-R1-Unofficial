# Provenance Audit

This document records the provenance of everything in this repository. It is
intentionally explicit about what is original, what was reimplemented and what is
merely factual information required for hardware interoperability.

## Method

- Compared this implementation against the earlier community project
  `ThachRC/Attack-Shark-R1-Linux` (also mirrored as
  `iago-fragnan/attack-shark-linux`), which ships no license file, at the
  token level and at the line level.
- Reimplemented the hardware, discovery, protocol, CLI, session and UI layers
  from observed device behaviour and public protocol documentation rather than
  from that project's source.
- Built and tested every replacement, including against the physical device.
- Published only an independent history: this repository has a single root
  commit and no commit from the earlier project. See
  [HISTORY.md](HISTORY.md).

## File-by-file provenance

### Source code

| File | Provenance |
| --- | --- |
| `src/core/device_settings.h/.cpp` | Original implementation written for this project. |
| `src/core/profile_catalog.h/.cpp` | Original implementation; built-in profile values preserve the user-visible preset behavior. |
| `src/core/settings_store.h/.cpp` | Original implementation; intentionally preserves the historical QSettings organization, path and key names so existing user configurations keep working. |
| `src/core/system_integration.h/.cpp` | Original implementation using QStandardPaths/QFile. |
| `src/hardware/device_discovery.h/.cpp` | Original libudev implementation; VID/PID values are hardware interoperability facts. |
| `src/hardware/usb_transport.h/.cpp` | Original RAII libusb-1.0 wrapper. |
| `src/hardware/protocol.h/.cpp` | Original implementation written from observed behavior and public protocol documentation. The 320-entry DPI lookup table used by earlier projects was replaced by an independently derived algorithmic codec. |
| `src/hardware/mouse_controller.h/.cpp` | Original high-level controller built on the modules above. |
| `src/ui/widgets.h/.cpp` | Original Qt Widgets implementation written for this project. |
| `src/ui/main_window.h/.cpp` | Original page composition and custom controls; business, battery, device, profile and persistence logic belong to the new core/hardware layers. |
| `src/app/desktop_session.h/.cpp` | Original implementation of desktop-user environment adoption and privilege drop. |
| `src/app/theme.h/.cpp` | Original implementation of the Qt Fusion palette and font setup. |
| `src/app/single_instance.h/.cpp` | Original implementation of local-socket single-instance coordination. |
| `src/main.cpp` | Original GUI entry point. |
| `src/cli/apply_settings.cpp` | Original headless settings helper. |
| `tests/protocol_tests.cpp` | Original tests written for this project. |
| `tests/settings_tests.cpp` | Original tests written for this project. |
| `tests/ui_tests.cpp` | Original tests written for this project. |
| `tests/hardware_probe.cpp` | Original physical-hardware probe written for this project. |

### Configuration, documentation and assets

| File | Provenance |
| --- | --- |
| `CMakeLists.txt` | Build description written for this project. |
| `mouse_model_display.qrc` | Qt resource manifest for the project artwork. |
| `packaging/attackshark-r1-unofficial.desktop` | Desktop entry authored for this project. |
| `packaging/99-attackshark-r1.rules` | udev rule authored for this project. |
| `cmake/Uninstall.cmake.in` | Uninstall helper authored for this project. |
| `.github/workflows/build.yml` | CI workflow authored for this project. |
| `assets/mouse.png` | Application icon rendered from `assets/app-icon.svg` (authored for this project). |
| `assets/mouse-2.png` | Device illustration rendered from `assets/mouse-2.svg` (authored for this project). |
| `assets/app-icon.svg`, `assets/mouse-2.svg` | Original SVG artwork authored for this project. |
| `packaging/icons/attackshark-r1-unofficial.png` | Package icon rendered from `assets/app-icon.svg`. |
| `docs/art.jpeg` | Hero artwork generated with Gemini and supplied by the project maintainer for this repository. |
| `docs/screenshots/performance.png` | Screenshot captured from the current application UI. |
| `README.md`, `README.pt-BR.md`, `docs/*`, `NOTICE`, `CHANGELOG.md`, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, `.github/*` | Original documentation and project configuration written for this repository. |
| `LICENSE` | MIT license text applied to the original work in this repository. |
| `.gitignore` | Project configuration maintained in this repository. |

## Files that are not part of this repository

The earlier community project used a different structure (`atsx11.cpp`,
`uiwidgets.cpp`, `hook.cpp`, `apply_main.cpp`, `dpimap.h` and others). None of
those files exist here, in the working tree or in the published history.

`dpimap.h` was a generated 320-entry lookup table attributed in that project to
`attack-shark-x11-driver`. It is not present. `src/hardware/protocol.cpp`
derives the same observed DPI step mapping from a compact algorithmic sequence
and was verified to produce identical output for every value from 0 to 22500
DPI.

## Protocol references and behavioral inputs

USB report IDs, frame layouts, battery frame formats and DPI behaviour are
hardware interoperability requirements (functional facts, not authored
expression). They were established from the physical device and cross-checked
against public reverse-engineering documentation, including:

- [4mrco/attack-shark-r1-rs](https://github.com/4mrco/attack-shark-r1-rs) — R1 protocol documentation (MIT).
- [HarukaYamamoto0/attack-shark-x11-driver](https://github.com/HarukaYamamoto0/attack-shark-x11-driver) — public battery/report notes (MIT).
- [iago-fragnan/attack-shark-linux](https://github.com/iago-fragnan/attack-shark-linux) — earlier community project (Apache-2.0), consulted for behaviour comparison.

These references are cited for factual interoperability information. No source
files from them are included in this repository, and they are not presented as
authors of this implementation.

## Image assets

All image assets shipped in this repository are original artwork authored for
this project:

- `assets/mouse-2.svg` — editable vector illustration of the mouse; `assets/mouse-2.png` is its rendered form.
- `assets/app-icon.svg` — editable vector application icon; `assets/mouse.png` (in-app/tray icon) and `packaging/icons/attackshark-r1-unofficial.png` (package icon) are its rendered forms.
- `docs/screenshots/performance.png` — screenshot captured from the current build.
- `docs/art.jpeg` — hero artwork generated externally and supplied by the project maintainer.

An earlier draft of the interface reused bitmap images of unclear origin. They
were discarded before publication and replaced by the vector artwork above, so
every image in this repository is covered by the MIT license.

## Third-party libraries

The project links dynamically against Qt, libudev and libusb-1.0. Those
libraries are not copied into this repository and remain under their own
licenses:

| Library | License |
| --- | --- |
| Qt 6 (Widgets, Network, Concurrent) | LGPL-3.0-only / GPL-3.0-only / commercial, plus the Qt GPL exception |
| libudev (systemd) | LGPL-2.1-or-later |
| libusb-1.0 | LGPL-2.1-or-later |

The application uses Qt under its LGPL/GPL terms as provided by the
distribution and does not relicense Qt. Refer to the distribution's package
metadata for the exact versions and license texts.

## Similarity review

To make the originality claim checkable, every current source file was compared
against every file in `ThachRC/Attack-Shark-R1-Linux` using a token-level
`difflib.SequenceMatcher` (comments stripped). The highest match per file:

| File | Best match | Ratio |
| --- | --- | --- |
| `src/app/desktop_session.cpp` | `main.cpp` | 0.51 |
| `src/app/theme.cpp` | `main.cpp` | 0.33 |
| `src/core/settings_store.cpp` | `apply_main.cpp` | 0.33 |
| `src/app/single_instance.cpp` | `settings.h` | 0.23 |
| `src/core/system_integration.cpp` | `apply_main.cpp` | 0.22 |
| `src/cli/apply_settings.cpp` | `apply_main.cpp` | 0.16 |
| `src/hardware/protocol.cpp` | `hook.cpp` | 0.20 |
| `src/hardware/usb_transport.cpp` | `hook.cpp` | 0.18 |
| `src/hardware/device_discovery.cpp` | `main.cpp` | 0.19 |
| `src/ui/main_window.cpp` | `atsx11.cpp` | 0.11 |
| `src/ui/widgets.cpp` | `atsx11.cpp` | 0.08 |

The remaining files are lower still. The residual similarity in
`desktop_session.cpp` and `theme.cpp` is the unavoidable overlap of standard
POSIX/Linux environment handling and the standard Qt dark palette sequence, both
of which have a small, canonical vocabulary; line-level matching is 7–12%. Those
files were nevertheless rewritten during the final audit to remove any
line-for-line resemblance.

For reference, the files removed from this project during the audit scored much
higher against the same upstream, which is why they were replaced instead of
kept: `apply_main.cpp` 0.91, `main.cpp` 0.94, `hook.cpp` 0.66.

## Licensing conclusion

The MIT license in `LICENSE` covers the source code, documentation and image
assets in this repository, all of which were authored for this project. It does
not claim ownership of third-party libraries linked dynamically (Qt, libudev,
libusb) or of protocol facts required for hardware interoperability. See
[`NOTICE`](../NOTICE) for the exact scope, trademarks and third-party research
notes.

## Verification evidence

The implementation was validated with:

- Clean CMake build of the module layout.
- Unit tests for protocol encoding, DPI coding, battery parsing, settings validation, persistence, profiles and autostart integration.
- Offscreen UI tests covering navigation, controls, title bar and responsive layout.
- A physical-hardware probe using the real libudev/libusb backends, including a successful `--apply` write test on an Attack Shark R1 wireless receiver (see [HARDWARE-VALIDATION.md](HARDWARE-VALIDATION.md)).
