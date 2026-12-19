#pragma once

namespace r1::app {

// When the GUI is launched with root privileges (for example through pkexec or
// sudo), move it back into the desktop user's session before creating the Qt
// application. This keeps the tray icon and settings in the user session.
void adoptDesktopUserEnvironment();
void dropToDesktopUserIfRoot();

} // namespace r1::app
