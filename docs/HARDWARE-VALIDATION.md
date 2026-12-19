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

### Settings persistence, verified by read-back

Writing a report and getting the right byte count only proves the transfer was
accepted. To prove the device actually stored the values, a distinctive DPI set
was written and then read back through feature report `0x04` on a fresh USB
handle:

```text
report 0x04 before (dpi bytes 8-13): 12 1c 38 4b 75 80   # 800/1200/2400/3200/5000/21800
write report 0x04 -> 56
GET 0x04 after -> 56
report 0x04 after (dpi bytes 8-13): 10 20 31 41 52 83    # 700/1400/2100/2800/3500/5600
expected encoded: 10 20 31 41 52 83
```

The read-back values match the encoder output byte for byte, and the active
stage byte (`24`) also survived the round trip. The user's own configuration was
then re-applied with `attackshark-r1-unofficial-apply` and verified again:

```text
dpi bytes: 12 1c 38 4b 75 80  active=2
expected : 12 1c 38 4b 75 80
```

So DPI stages, the active stage and the angle-snap/ripple flags are genuinely
persisted by the device, not merely accepted on the wire.

### Feature-report reads

Reading feature reports back from the device succeeds once the request type is
encoded correctly (`wValue = 0x0300 | reportId`, `wIndex = interface 2`):

```text
GET feature id=0x0b len=8  -> 8: 02 00 12 1f 0a 02 1f 17
GET feature id=0x06 len=9  -> 9: 02 00 12 1f 0a 02 1f 17 ff
GET feature id=0x05 len=15 -> 15: 02 00 12 1f 0a 02 1f 17 ff ...
```

An earlier failed attempt used `wValue = 0x0000`, which the device rejects with
`LIBUSB_ERROR_PIPE` (`-9`). That was a bug in the diagnostic tool, not in the
application, which only writes reports.

### DPI codec equivalence

The algorithmic DPI codec was compared against the 320-entry step table used by
the legacy implementation for every value from 0 to 22500 DPI: **0 mismatches**.
The two apparent non-monotonic jumps (at 10010 and 20110 DPI) exist in the
hardware's own mapping and are therefore preserved.

### USB permissions

Non-root access was confirmed directly: opening `/dev/bus/usb/003/015` read-write
as the normal desktop user succeeds, and `udevadm info` reports
`TAGS=:seat:uaccess:` on both the USB node and the HID nodes. Two rules are in
play on this machine — a pre-existing `MODE="0666"` rule from another tool and
this project's `uaccess` rule; both were checked with `udevadm verify` (1 file
checked, 0 failures).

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
  directories it created.

A system-wide staging install (`-DCMAKE_INSTALL_PREFIX=/usr` with `DESTDIR`)
places the two binaries in `/usr/bin`, the entry and 512×512 icon under
`/usr/share`, and `99-attackshark-r1.rules` in `/usr/lib/udev/rules.d`. The udev
rule is skipped for non-`/usr` prefixes because udev does not read per-user
directories; `-DR1_INSTALL_UDEV_RULES=ON` forces it.

### Connection loss

The device can be reset through libusb without root and is rediscovered
afterwards:

```text
before-reset: usb=3/14 battery(avail=0 charging=0 pct=-1)
libusb_reset_device rc=0
after-reset:  usb=3/14 battery(avail=0 charging=0 pct=-1)
```

The device was rediscovered after the reset and remained usable for writes.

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

- Polling-rate measurement with an external tool. The 125/250/500/1000 Hz
  reports are accepted and read back, but the effective report interval was not
  measured independently.
- The angle-snap and ripple-control flags were written and read back, but their
  effect on pointer behaviour was not verified by observation.
- The LED modes were not visually confirmed on the physical mouse.
- Device behaviour during a deliberate mid-session radio drop (the receiver was
  reset through libusb, but the radio link itself was not severed).
- Living with the device for a full discharge cycle; the battery was observed at
  100% only.

## Reproducing these checks

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure       # hardware test skips if absent
./build/tests/r1_hardware_probe                  # read-only probe
./build/tests/r1_hardware_probe --apply          # writes saved settings
```
