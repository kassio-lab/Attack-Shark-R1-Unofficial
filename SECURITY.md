# Security Policy

## Supported versions

This project is in early development. The current public pre-release is `v0.1.0-alpha.2`; security fixes are applied to the `main` branch. Older releases, commits and side branches are not actively maintained.

## Reporting a vulnerability

Please do not report security vulnerabilities through public issues or pull requests.

Report them privately to the repository maintainer through GitHub's private vulnerability reporting / Security Advisories for this repository, or contact the maintainer privately through GitHub if advisories are unavailable. Include:

- A description of the issue and its potential impact
- Steps to reproduce or a proof of concept
- Affected files, commits or features
- Any relevant environment details
- Whether you have shared the report elsewhere

Please allow reasonable time for review and a fix before public disclosure.

## Scope

Security-relevant areas of this project include, for example:

- Handling of USB device discovery and reports through libudev and libusb
- The root-to-desktop-user privilege drop in `main.cpp` when launched as root
- Local single-instance IPC through `QLocalServer`
- Autostart desktop entry creation and path handling
- Configuration storage through Qt `QSettings`

General application bugs, UI glitches and device compatibility problems should be reported through the regular issue tracker unless they have a security impact.

## Notes

- The application communicates directly with USB hardware and may require access permissions for the mouse interface. Do not post raw device dumps containing personal or sensitive information.
- Original source code, documentation and artwork are MIT-licensed. Third-party libraries and protocol references are documented in `docs/PROVENANCE.md` and `NOTICE`.
