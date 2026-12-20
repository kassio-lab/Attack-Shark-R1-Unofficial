# Hardware validation

This document records what has actually been exercised against a physical
Attack Shark R1 and, just as importantly, what has not. Nothing here is
simulated: entries describe commands that were run against real hardware, and
unverified behaviour is listed as pending instead of assumed.

## Scope

The checks below are grouped into three states:

- **Verified** — run against the physical device, output quoted.
- **Pending** — requires a device state or hardware that was not available; the
  reason is recorded instead of a guess.
- **Validated without hardware** — build, install, permission, autostart and
  uninstall behaviour exercised on the test machine without touching the device.

## Test machine

| Item | Value |
| --- | --- |
| Distribution | CachyOS (Arch-based, rolling) |
| Qt | 6.12.1 (`qt6-base`) |
| libusb | 1.0.30 |
| systemd / libudev | 262 |
| Device | `1d57:fa60` — 2.4 GHz wireless receiver (wired IDs `1d57:fa61` / `1d57:fa55` also recognised) |

## Verified

### Device discovery

`r1.hardware.probe` and the dev-only enumeration tool both report exactly one
device on this machine:

```text
Discovered 1 input device(s):
  /dev/input/mouse0 | 2.4G Wireless Device | VID:1d57 PID:fa60
Preferred input node: /dev/input/mouse0
```

The preferred-node logic resolves the input node to its USB parent and reports
the bus/address that matches `lsusb`. The device re-enumerated during the audit
(`3/14` → `3/15`) and discovery followed it without a restart.

### Configuration writes (DPI, polling rate, power, lighting)

`r1_hardware_probe --apply` sends the three write reports (polling, config, DPI)
and returns success:

```text
Write test result: OK (rc=0)
```

Sending the same reports individually returns the full expected transfer length
for each report (`SET 0x06 -> 9`, `SET 0x05 -> 15`, `SET 0x04 -> 56`), confirming
that the wireless report lengths and checksums are accepted by the device.

### What a feature-report read actually returns

An earlier revision of this document claimed that writing a DPI set and reading
feature report `0x04` back proved the device had stored it. That claim was
wrong, and it is retracted here with the measurements that disproved it.

`GET_FEATURE` on interface 2 (`wValue = 0x0300 | reportId`, `wIndex = 2`) does
not return per-report stored state. It returns a single shared buffer:

```text
# No SET in this process: the buffer holds unrelated queued bytes.
GET 0x06 #1..#6 (six identical reads): 01 85 29 95 3f b1 01 85 2a
GET 0x0c (report id never written):     01 85 29 95 3f b1 01 85 2a
GET 0x0d (report id never written):     01 85 29 95 3f b1 01 85 2a

# After one SET 0x06 (polling 500 Hz), the SAME bytes come back for every id.
SET 0x06 rc=9
GET 0x06 first :  06 09 01 01 fe 00 00 00 00
GET 0x06 second:  06 09 01 01 fe 00 00 00 00
GET 0x06 third :  06 09 01 01 fe 00 00 00 00
```

Three report IDs the device was never written return identical bytes, and the
payload returned after a write is the written payload with its own report
header (`06 09 01 01 fe ...`) intact. A 56-byte read after a 56-byte DPI write
returned that payload byte for byte (`echo match: YES`). The read is an echo of
the last `SET`, not a query of stored configuration.

Consequently:

- A successful write proves only that the device **accepted** the transfer with
  the expected length. All three write reports do: `SET 0x06 -> 9`,
  `SET 0x05 -> 15`, `SET 0x04 -> 56`.
- Device-side persistence of individual reports is **not** established by
  read-back and is listed as pending below. Only behavioural observation (the
  pointer actually moving at the configured DPI, the LED actually changing)
  can establish it.
- Any earlier "read-back" output was therefore evidence about the USB buffer,
  not about device state. The claim has been removed from the README and the
  release notes as well.

The application itself never issues a `GET_FEATURE` request; it only writes
reports, so this diagnostic behaviour has no effect on how the app works.

### Settings the user can see persisted

What *is* verified is the application-side round trip: the configuration file
keeps the last applied values, and re-applying them after a restart reproduces
the same three write reports.

```text
[General]
dpiValues=800, 1200, 2400, 3200, 5000, 21800
dpiActive=2
```

Re-applying with `attackshark-r1-unofficial-apply` reports
`Settings applied successfully` and the stored values are unchanged.

### DPI codec equivalence

The algorithmic DPI codec was compared against the 320-entry step table used by
the legacy implementation for every value from 0 to 22500 DPI: **0 mismatches**.
The two apparent non-monotonic jumps (at 10010 and 20110 DPI) exist in the
hardware's own mapping and are therefore preserved.

### USB permissions

Non-root access was confirmed directly: opening `/dev/bus/usb/003/015` read-write
as the normal desktop user succeeded, and `udevadm info` reports
`TAGS=:seat:uaccess:` on both the USB node and the HID nodes. Re-checked on this
revision after the receiver re-enumerated: `/dev/bus/usb/003/017` is
`crw-rw-rw-` and read-write as the desktop user, with
`TAGS=:uaccess:seat:` on it and `TAGS=:seat:uaccess:` on `/dev/hidraw1`.

Two rules are in play on this machine — a pre-existing `MODE="0666"` rule from
another tool and this project's `uaccess` rule; both were checked with
`udevadm verify` (1 file checked, 0 failures). The project rule ships in the
repository and is installed only by a system-wide `cmake --install`; it has not
been installed system-wide on this machine yet because that needs root.

### Packaging and desktop integration

Installed and removed for real, without root, in a per-user prefix:

```text
Installing: ~/.local/bin/attackshark-r1-unofficial
Installing: ~/.local/bin/attackshark-r1-unofficial-apply
Installing: ~/.local/share/applications/attackshark-r1-unofficial.desktop
Installing: ~/.local/share/icons/hicolor/512x512/apps/attackshark-r1-unofficial.png
```

- `desktop-file-validate` passes with no output.
- `update-desktop-database` indexes the entry successfully.
- The installed GUI starts offscreen and stays running; the installed helper
  applies saved settings to the device (`Settings applied successfully`).
- `cmake --build build --target uninstall` removes every installed file and the
  directories it created, including empty parents such as
  `share/icons/hicolor/512x512`. Directories that still hold files from another
  package are preserved: a re-run with a foreign file inside the icon and `bin`
  directories left those files and their directories in place.

A system-wide staging install (`-DCMAKE_INSTALL_PREFIX=/usr` with `DESTDIR`)
places the two binaries in `/usr/bin`, the entry and 512×512 icon under
`/usr/share`, and `99-attackshark-r1.rules` in `/usr/lib/udev/rules.d`. The udev
rule is skipped for non-`/usr` prefixes because udev does not read per-user
directories; `-DR1_INSTALL_UDEV_RULES=ON` forces it.

### Connection loss

The device can be reset through libusb without root and is rediscovered
afterwards. Re-run for this revision, with the receiver at a different address
because the device had re-enumerated during earlier tests:

```text
before: /dev/input/mouse0
usb 3/17 1d57:fa60
libusb_reset_device rc=0
after: /dev/input/mouse0 usb 3/17
battery after reconnect: avail=0 pct=-1
```

Discovery followed the device through the reset and it remained usable for
writes; `avail=0` means the mouse itself was idle, which is expected (see
battery telemetry below), not a failure of the reconnect path.

### Concurrent USB access (GUI + headless helper)

The GUI refreshes the battery in a worker thread while the user can press Apply,
and the headless helper is a separate process that writes the same interface.
On the pre-fix build these collided and the loser failed with a bare transfer
error. Reproduced on the physical device with two processes:

```text
# Before the fix: main-thread apply while a battery read is in flight
apply latency: 8 ms (readDone=0)
main apply: rc=-5 (USB transfer failed)
```

Two fixes were applied and then re-measured:

- In-process requests now serialize on a mutex, and a battery read yields as
  soon as a write is pending, so Apply waits for the read instead of failing.
  Measured on the device: the apply succeeds and completes in about 1 s (one
  interrupt-read timeout), never with a transfer error:

  ```text
  worker read: avail=1 pct=100
  apply latency: 1064 ms (readDone=1)
  main apply: rc=0 (OK)
  ```

- Across processes, a lock file in `$XDG_RUNTIME_DIR` serializes the interface.
  The wait is bounded per caller: the GUI runs Apply on its window thread and
  waits at most 2 s, the headless helper has no UI and waits up to 9 s. Both
  report a clear message rather than a generic failure when the device stays
  busy. Measured with a lock held by another process:

  ```text
  gui      wait=2000 -> -4 (Device busy — another Attack Shark tool is using
                       it, try again) in 2007 ms
  headless wait=9000 -> -4 (Device busy — another Attack Shark tool is using
                       it, try again) in 9031 ms
  ```

  An earlier revision of this fix used a single 9 s wait for both callers,
  which would have frozen the GUI for nine seconds on a click; the caller-bound
  wait above replaced it. When the device is free the wait is not taken: an
  apply takes about 720 ms (three reports at the 300 ms command spacing).

  ```text
  # Lock held by a simulated other process for 12 s:
  [attackshark-apply] Could not apply settings to /dev/input/mouse0: Device busy
  — another Attack Shark tool is using it, try again (-4)
  apply_rc=1

  # Real GUI running with its 60 s battery refresh: three consecutive applies
  Settings applied successfully to /dev/input/mouse0   (rc=0)
  Settings applied successfully to /dev/input/mouse0   (rc=0)
  Settings applied successfully to /dev/input/mouse0   (rc=0)

  # Two concurrent helpers:
  A_rc=0  B_rc=0   (both "Settings applied successfully")
  ```

### Discovery without /dev/input/mouseN

Some kernel configurations set `CONFIG_INPUT_MOUSEDEV` off, which removes the
`/dev/input/mouse*` nodes that discovery originally required. Enumeration now
falls back to `/dev/input/event*` nodes that udev tags `ID_INPUT_MOUSE` when no
mouse node exists. Verified on this machine: with mouse nodes present the
default path is unchanged and still selects `/dev/input/mouse0`; the fallback
can be requested explicitly.

```text
mouse-only: 1   /dev/input/mouse0 | 2.4G Wireless Device | 1d57:fa60
with events: 2  /dev/input/event4 | 2.4G Wireless Device | 1d57:fa60
                /dev/input/mouse0 | 2.4G Wireless Device | 1d57:fa60
preferred(default): /dev/input/mouse0
```

### UI behaviour checked without the mouse

Three interface states were rendered and inspected on this machine (Wayland and
Xwayland produced identical output):

- **No device connected** — the device selector shows "No Attack Shark device
  found" in muted grey with no chevron, instead of a blank field, and the title
  bar reports **Battery Info unavailable** with an explanatory tooltip.
- **Apply in flight** — a wait cursor is shown for the ~720 ms the write takes
  and is released before the result dialog opens.
- **Button captions at every supported size** — 640×440 through 1920×1080: no
  caption is clipped, including "Cancel" on the Settings page. This is enforced
  by `r1.ui`, which fails on the previous build (8 assertions) and passes now.

## Not verified — pending hardware state

### Battery telemetry

Battery reads are intermittent, tracking the device's own power state. While
the mouse was awake, repeated reads were stable:

```text
20:28:51 Battery read: available=yes charging=no percent=100
20:28:54 Battery read: available=yes charging=no percent=100
20:28:58 Battery read: available=yes charging=no percent=100
```

While it was idle, the same command returned:

```text
Battery read: available=no charging=no percent=-1
```

The cause was investigated rather than assumed:

- The receiver's vendor collection endpoints were all monitored: interface 2 /
  endpoint `0x83`, plus `0x82` and `0x84` on interfaces 1 and 3. None delivered
  frames for up to 100 seconds, before and after a `libusb_reset_device`.
- Reading the mouse's own HID interface through `/dev/hidraw1` produced **zero**
  reports over 6 and then 100 seconds — no motion, no button data, no battery
  frames.
- Writing configuration reports succeeds (see above) but produced no
  acknowledgement frame, which the protocol documentation describes as the
  device-to-host event channel.

Together these indicate the mouse itself was asleep or out of radio range, with
only the receiver enumerated on USB.

The decode path is nevertheless confirmed on real hardware. Starting the
application with a fresh configuration directory produced:

```text
$ cat $XDG_CONFIG_HOME/AttackSharkR1Unofficial/app.conf
[General]
lastBatteryPercent=100
```

That key is written only in the success branch of the battery handler, and the
matching window rendered **Battery: 100%** in the title bar at the same time.
In other words, one live read succeeded, the value was decoded, persisted and
displayed. Immediately afterwards, 100 seconds of continuous listening on both
`0x83` and `0x84`, plus 100 seconds of direct `/dev/hidraw1` reads, returned zero
frames, so the failure mode is the device going idle rather than a protocol
error.

Pending: observe a charging transition and verify that the percentage decreases
over a discharge cycle. Both require a deliberate battery run-down; the
percentage has only been observed at 100% so far. The behaviour to expect is
that telemetry is available while the device is transmitting and the UI keeps
the last known value otherwise.

### Wired mode

The `fa61`/`fa55` wired path (`Charging via USB`, no percentage) has not been
exercised because only the wireless receiver was connected. The code path is
covered by unit tests, not by hardware.

### Not exercised on hardware

- Device-side persistence of any individual report. Writes are accepted with
  the expected length, but feature-report reads echo the last write, so they
  cannot confirm storage (see above).
- Polling-rate measurement with an external tool. The 125/250/500/1000 Hz
  reports are accepted by the device, but the effective report interval was not
  measured independently.
- The angle-snap and ripple-control flags were written, but their effect on
  pointer behaviour was not verified by observation.
- The LED modes were not visually confirmed on the physical mouse.
- Device behaviour during a deliberate mid-session radio drop (the receiver was
  reset through libusb, but the radio link itself was not severed).
- Living with the device for a full discharge cycle; the battery was observed at
  100% only.

## Manual procedures for the remaining pending checks

These cannot be automated from this machine: they need a human looking at the
mouse, an external measurement of the USB traffic, or hours of unattended
battery drain. Each procedure below is written so the result is unambiguous.

### Effective polling rate

Report-rate configuration is accepted by the device, but the *effective* rate
was never measured. To measure it without special hardware, count USB
interrupt-IN packets from the mouse endpoint while moving the pointer:

```sh
# 1. Confirm the endpoint. Interface 2 / 0x83 carries the vendor reports.
lsusb -d 1d57:fa60 -v 2>&1 | grep -A2 "bInterfaceNumber *2"

# 2. Capture USB traffic for 10 s while you move the mouse continuously.
#    (usbmon needs root once; the capture file itself is plain data.)
sudo modprobe usbmon
sudo tshark -i usbmon3 -f "usb.device_address == <addr>" \
     -a duration:10 -T fields -e usb.capdata > /tmp/usbmon.txt

# 3. Apply 1000 Hz, repeat the capture, and compare packet counts.
```

Expected for a correct implementation: the packet rate for "500 Hz" is about
half of the "1000 Hz" rate, and both are close to the configured value. Record
the two counts in the table below. If the counts are identical the setting is
not taking effect, which is a bug worth reporting.

### Angle Snap and Ripple Control

Both flags are written in the config report but their effect is a pointer
behaviour change, so only observation can confirm them.

1. Set a high DPI (1600+) so small movements are visible.
2. With Angle Snap **off**, draw a slow horizontal line in a paint program; the
   stroke should wobble vertically by a few pixels.
3. Turn Angle Snap **on**, apply, and repeat: the same stroke should be visibly
   straighter (the device snaps near-horizontal movement to exactly horizontal).
4. For Ripple Control, set a low DPI (400) and make short slow movements; with
   it on, small jitter should be damped compared with off.

Record "effect observed / no change / not distinguishable".

### LED modes

1. Cycle through Disabled, Breathing, Neon and Color Breathing and press Apply.
2. Confirm the mouse LED actually changes for each mode, and that Disabled turns
   the lighting off.
3. Confirm the setting survives unplugging and reconnecting the receiver.

### Battery discharge and charging

The percentage has only ever been observed at 100%.

1. Unplug the charging cable and use the mouse normally until the title bar
   shows a value below 100%.
2. Note the percentage and the elapsed time at 2-3 points, to confirm the value
   *decreases* rather than staying pinned.
3. Plug the cable back in and confirm the UI switches to the charging state.
4. Confirm the tooltip keeps the last known percentage while the device is idle.

### Deliberate radio drop

The receiver was reset through libusb, which is not the same as losing the
radio link.

1. With the app open and a device selected, power the mouse off (or move it out
   of range) mid-session.
2. Confirm the UI reports the device as unavailable without crashing, and that
   the window stays responsive.
3. Power it back on and confirm the next manual refresh or the 60 s timer picks
   it up again.

## Reproducing these checks

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure       # hardware test skips if absent
./build/tests/r1_hardware_probe                  # read-only probe
./build/tests/r1_hardware_probe --apply          # writes saved settings
```
