# Contributing to Attack Shark R1 Unofficial

Thank you for considering a contribution. This project is an independent, community-driven Linux utility for the Attack Shark R1 mouse, and careful bug reports and hardware test results are as valuable as code changes.

## Before you start

- Open an issue to discuss larger changes, new device support or protocol changes before writing a large patch.
- Keep changes focused. Avoid mixing unrelated refactors, UI changes and protocol changes in the same pull request.
- Do not include build artifacts, temporary files, credentials or personal device dumps.
- Original source code and documentation are licensed under MIT (see `LICENSE`). Bundled historical image assets have separate provenance documented in `docs/PROVENANCE.md`; do not relicense them without confirming their rights.
- If you are contributing on behalf of an employer or another rights holder, mention any licensing constraints in your issue or pull request.

## Development setup

Requirements:

- Linux desktop environment
- C++17 compiler, CMake 3.16+, `pkg-config`
- Qt Widgets, Qt Network and Qt Concurrent development packages
- `libudev` and `libusb-1.0` development packages

On Arch Linux / CachyOS:

```sh
sudo pacman -S --needed cmake base-devel pkg-config qt6-base libusb systemd-libs
```

Build the project from the repository root:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
```

Run the GUI:

```sh
./build/attackshark-r1-unofficial
```

Install locally (optional):

```sh
sudo cmake --install build
```

## Making changes

- Follow the existing C++17 and Qt Widgets style in the surrounding files.
- Keep all UI strings and code comments in English.
- Preserve the existing visual design at the 1336×754 reference size unless the change is specifically about the UI.
- Keep responsive behavior intact when changing layouts or widgets. Test compact and large window sizes.
- Preserve the device protocol behavior in `src/hardware/protocol.cpp`. If you change report encoding, timing or device discovery, explain the hardware evidence and references behind it.
- Keep the layering intact: hardware access belongs in `src/hardware`, application state in `src/core`, and presentation in `src/ui`.
- Avoid adding dependencies unless there is a clear need and the project can reasonably require them.
- Follow the provenance notes in `docs/PROVENANCE.md` when adding assets or code derived from external documentation.

## Validation

Before opening a pull request:

1. Make sure the project builds cleanly with the commands above.
2. Run the automated tests:

   ```sh
   ctest --test-dir build --output-on-failure
   ```

   The unit, settings and UI tests do not require hardware. `r1.hardware.probe` requires a physical Attack Shark mouse and is skipped automatically by CTest when none is present.
3. Launch the GUI and verify the affected page or interaction.
4. If your change touches device communication, test it on real hardware and state the model, connection mode (wireless dongle or USB cable), battery state and observed result. The manual `--apply` probe writes settings to the connected mouse, so use it deliberately:

   ```sh
   ./build/tests/r1_hardware_probe --apply
   ```

5. Check that no build output, generated files or unrelated changes are staged.

In your pull request, describe what you tested and what could not be tested. There is currently no CI pipeline in the repository; local verification is required.

## Commit and pull request guidelines

- Use clear commit messages describing the change and why it was made.
- Keep commits reasonably scoped.
- Fill out the pull request template, including the validation checklist.
- Link related issues when applicable.
- Do not force-push or rewrite shared history.

## Reporting bugs and requesting features

Use the issue templates in `.github/ISSUE_TEMPLATE/`. Useful details for bug reports include:

- Distribution and version
- Desktop session (X11 or Wayland)
- Qt version
- Mouse model and connection mode
- Exact steps to reproduce
- Expected and actual behavior
- Relevant terminal output or application logs

Please remove personal information from logs before posting.

## Security issues

Do not report security vulnerabilities through public issues. Follow [SECURITY.md](SECURITY.md).

## Community

By participating in this project, you agree to follow the [Code of Conduct](CODE_OF_CONDUCT.md).
