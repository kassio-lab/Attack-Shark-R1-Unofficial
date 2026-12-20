# Hardware validation

This document records what has actually been exercised against a physical
Attack Shark R1 and, just as importantly, what has not. Nothing here is
simulated: entries describe commands that were run against real hardware, and
unverified behaviour is listed as pending instead of assumed.

## Scope and status labels

The checks below use four statuses:

- **`FUNCIONA`** — the complete workflow was exercised against the physical
  device and produced independent evidence (firmware ACK and read-back, or an
  observable system result), or a system-level feature was measured directly.
- **`PARCIAL`** — part of the chain is confirmed on hardware, but a required
  independent observation is still missing (most often the physical mouse
  behaviour: pointer movement, LED appearance, click latency, timer expiry, or
  effective polling rate).
- **`NÃO FUNCIONA`** — the command was exercised and the expected hardware
  behaviour did not occur.
- **`NÃO VALIDADA`** — not exercised on hardware; usually because the required
  device variant, state or external measurement was not available.

**Firmware state is not the same as observed physical behaviour.** A write ACK
plus a Report `0xA0` read-back proves the firmware accepted and now reports the
configured values. It does not by itself prove how the sensor or LED behaves in
the physical mouse. Those observations are listed separately as pending.

## Test machine

| Item | Value |
| --- | --- |
| Distribution | CachyOS (Arch-based, rolling) |
| Qt | 6.12.1 (`qt6-base`) |
| libusb | 1.0.30 |
| systemd / libudev | 262 |
| Device | `1d57:fa60` — 2.4 GHz wireless receiver (wired IDs `1d57:fa61` / `1d57:fa55` are recognised but did not have hardware attached) |
| Current USB address during the last tests | Bus 003, Device 019 |

## Status summary

| Funcionalidade | Hardware evidence | Physical effect / external measurement | Status |
| --- | --- | --- | --- |
| Device discovery and input-node resolution (`/dev/input/mouse0`) | `r1.hardware.probe` reports `/dev/input/mouse0 \| 2.4G Wireless Device \| 1d57:fa60`; preferred path resolves to USB bus/address; `/dev/input/event*` fallback verified earlier | Input node and USB address matched `lsusb` | `FUNCIONA` |
| USB write protocol: wireless ACK (`03 10 50 <status> <id>`) | Every report (`0x0C`, `0x04`, `0x05`, `0x06`) produced `03 10 50 00 <id>`; a corrupted checksum produced reject `03 10 50 01 04` with unchanged read-back; interleaved battery frame `03 10 40 01 0a` was ignored | Firmware state changed only when ACK status was `0` | `FUNCIONA` |
| Report `0xA0` read-back handshake | `SET_FEATURE(0xA0)` + `GET_FEATURE(0xA0)` (`buf[1] == 1`) + `GET_FEATURE(target)` returned firmware state byte-for-byte in a separate process after the write session closed | Independent of the write session; values survived closing/reopening the USB session and an earlier `libusb_reset_device` | `FUNCIONA` |
| Polling rate (`0x06`): 125/250/500/1000 Hz | ACK + read-back matched all four rates on hardware: 125 Hz (`08 f7`), 250 Hz (`04 fb`), 500 Hz (`02 fd`) and 1000 Hz (`01 fe`) | Effective report interval not measured with `usbmon`/`tshark` | `PARCIAL` |
| DPI stages and active stage (`0x04`) | ACK + read-back matched six distinct stages `400, 800, 1600, 2400, 3200, 6000` (active stage 5); default `800, 1200, 2400, 3200, 5000, 21800` (active stage 2); and the boundary set `800, 10100, 12000, 12001, 18000, 22000` (active stage 6) with mid-range flags `00 01 01 00 00 00` and over-12k mask `0x38` | Physical cursor DPI / sensor movement not measured | `PARCIAL` |
| Angle Snap | Flag written with ACK; read-back reflected `false` (original) and `true` (test) | Pointer path straightening not observed by a human/instrument | `PARCIAL` |
| Ripple Control | Flag written with ACK; read-back reflected `false` (original) and `true` (test) | Jitter damping not observed by a human/instrument | `PARCIAL` |
| Key Response / Debounce | Read-back matched `10 ms` (default), `12 ms` and `50 ms` (boundary test) in `0x05[10]`; all even values 4–50 ms unit-tested | Click-to-report latency not measured externally | `PARCIAL` |
| Sleep timer | Read-back matched `1 min` (default), `2 min` and `30 min` (boundary test) in `0x05[9]` | Actual sleep timing not observed | `PARCIAL` |
| Deep sleep timer | Read-back matched `5 min` (default), `35 min` and `40 min` (boundary test) in `0x05[4..5]` | Actual deep-sleep timing not observed | `PARCIAL` |
| LED / lighting modes | All four modes were written and read back on hardware: `Disabled` (`0x00`), `Breathing` (`0x20`), `Neon` (`0x30`) and `Color Breathing` (`0x40`) | Physical LED state/colour not observed | `PARCIAL` |
| Full settings Apply + read-back verification | New path sends `0x0C` sync preamble + `0x04` + `0x05` + `0x06`, waits for ACK on each, then verifies all three reports through `0xA0`. Six configurations were applied with `rc=0` in ~1.7–1.9 s each, every field matched an independent read-back, and the GUI Apply click-through succeeded five times in a row with the firmware read-back matching what the GUI selected | Persistence across a real power cycle (unplug/power-off) not tested | `PARCIAL` |
| Failure handling: reject / ACK timeout | Firmware reject packet observed on hardware; ACK timeout observed through the helper (`rc=1`, result `-7`) when the mouse stopped responding; all result codes have human-readable messages | Read-back-mismatch path (`VerificationFailed`) is unit-tested only; not triggered on hardware | `PARCIAL` |
| Profiles (`Default`, `Efficiency`, `Workstation`, `Performance`) | Profile overlay logic unit-tested; profile Apply goes through the same verified `applySettings` path used by the verified GUI Apply click-through and saves only after `Ok` | The profile button itself was not clicked on a live desktop in this revision; the shared apply path is hardware-verified | `PARCIAL` |
| Concurrent access (GUI + helper, cross-process lock) | In-process mutex, pending-writer priority for battery reads and the `flock` lock file remain in place. Re-measured after the async change: with another process holding the lock, the helper returned `-4` (DeviceBusy) with the clear message after ~9.1 s instead of a transfer error | The GUI apply worker is confirmed on hardware both not to block the window (146 event-loop ticks) and to complete the apply successfully; a click-through while another tool holds the lock was not performed | `PARCIAL` |
| Wired USB mode (`1d57:fa61` / `1d57:fa55`) | Report formats and retry rules are covered by unit tests | No wired device available to connect | `NÃO VALIDADA` |
| Battery percentage, charging and discharge | Earlier revision observed live frames at 100% (decoded, persisted and displayed). During this audit the mouse was often idle/asleep and delivered no battery frames | Charging transition and discharge below 100% not observed | `PARCIAL` |
| Power-cycle persistence (unplug receiver/mouse or power off) | State survives closing the USB session and `libusb_reset_device` | Real power loss not tested | `NÃO VALIDADA` |

No entry in the table above is marked `NÃO FUNCIONA`; that means no tested
feature still reproduced the original failure after the fix, not that the
physical effects have all been observed.

## Root cause and fix (wireless write synchronization)

The previous implementation sent the three feature writes with a fixed 300 ms
sleep between them and closed the USB interface immediately after the final
`SET_FEATURE`. The wireless receiver firmware processes a write only when the
host reads its acknowledgment frame from Interrupt IN endpoint `0x83`:

```text
03 10 50 <status> <report_id>
```

Observed on hardware for the current protocol:

- `0x0C` sync preamble: ACK `03 10 50 00 0c`
- `0x04` DPI/sensor report: ACK `03 10 50 00 04`
- `0x05` config/power/lighting report: ACK `03 10 50 00 05`
- `0x06` polling report: ACK `03 10 50 00 06`
- Battery/event frames such as `03 10 40 01 0a` are interleaved and must be
  ignored while waiting for the matching report ACK.
- A `0x04` report with a deliberately corrupted checksum was answered with
  `03 10 50 01 04` (non-zero status = rejection); a subsequent read-back was
  unchanged.

With the old code, the helper exited `rc=0` while `0x04` read-back still held
the previous DPI values. `0x06` and `0x05` happened to apply because their ACKs
arrived during the fixed sleeps before the next report; the final `0x04` was
lost when the session closed before its ACK was read.

A libusb diagnostic (`r1ctl`) waiting for the ACK of every report and closing
immediately after the last ACK applied all three reports, and the independent
read-back matched byte-for-byte. The application now does the same in
`src/hardware/mouse_controller.cpp`:

1. Serialize USB access with the in-process mutex and cross-process lock.
2. Claim interface 2 and send `0x0C` sync preamble, then `0x04`, `0x05`, `0x06`.
3. On wireless, wait for the matching `03 10 50 <status> <id>` ACK after every
   `SET_FEATURE` (bounded retries, ignoring battery/event frames). Status `0`
   is required; non-zero returns `DeviceRejected`; no ACK returns
   `AcknowledgmentTimeout` and the GUI/helper show a clear message without
   saving the settings.
4. Read `0x06`, `0x05` and `0x04` back through the `0xA0` handshake and compare
   the decoded values with the requested settings. A mismatch is reported as
   `VerificationFailed`; a failed handshake/read is `ReadbackFailed`.
5. On wired hardware (not available for testing), the reference behavior of
   five attempts with a 200 ms settle delay after an accepted `SET_FEATURE` is
   retained; there is no wireless ACK channel in wired mode.

### Reproduced good run with temporary test settings

Using a temporary `XDG_CONFIG_HOME` (`/tmp/opencode/testcfg`) so the user's
real configuration was untouched, these settings were applied:

```text
pollingRate=3 (1000 Hz)
keyRespTime=12 ms
angleSnap=true
rippleControl=true
sleepTime=2 min
deepSleepTime=35 min
colorMode=1 (Breathing)
dpiActive=5
dpiValues=400, 800, 1600, 2400, 3200, 6000
```

Output from the helper:

```text
[attackshark-apply] Settings applied successfully to /dev/input/mouse0
rc=0
```

Independent read-back in a separate process after the helper closed
(`hwtool /dev/hidraw2 query ...`):

```text
result n=56: 04 38 01 01 01 3f 00 00 09 12 25 38 4b 8d 00 00 00 00 00 00 00 00 00 00 05 ff ... 02 0e cb 00 00 00 00
result n=15: 05 0f 01 20 21 38 00 00 ff 04 06 01 82 00 00
result n=9 : 06 09 01 01 fe 00 00 00 00
```

Decoded: Angle Snap on, Ripple Control on, six enabled stages
(`400, 800, 1600, 2400, 3200, 6000`), active stage 5, LED mode Breathing,
sleep 2 min, deep sleep 35 min, key response 12 ms, polling 1000 Hz. Repeating
the apply produced the same values and `rc=0` in about 1.7 s.

A default-settings apply also read back the original values
(`800, 1200, 2400, 3200, 5000, 21800`, active stage 2, LED Disabled, sleep
1 min, deep sleep 5 min, key response 10 ms, 125 Hz).

### Boundary and encoding matrix on hardware

The earlier boundary attempt failed only because the mouse had gone idle. After
waking it, the same temporary configuration was applied and succeeded. The
helper returned `rc=0` in about 1.8 s, and an independent read-back in a
separate process confirmed the firmware state:

```text
04 38 01 01 01 3f 38 38 12 76 8d 8e d3 81 00 00 00 01 01 00 00 00 00 00 06 ...
05 0f 01 40 21 88 00 00 ff 3c 19 02 3d 00 00
06 09 01 02 fd 00 00 00 00
```

Decoded from `0x04`: Angle Snap on (`[3]=01`), Ripple Control on (`[4]=01`),
enabled mask `0x3f`, over-12k mask `0x38` (`[6]==[7]`), stage registers
`12 76 8d 8e d3 81` for `800, 10100, 12000, 12001, 18000, 22000`, mid-range
flags `00 01 01 00 00 00` (stages 2 and 3), active stage `6`. From `0x05`:
Color Breathing (`[3]=0x40`), deep sleep 40 min (`[4..5]=0x21 0x88`), sleep
30 min (`[9]=0x3c`), key response 50 ms (`[10]=0x19`). From `0x06`: 500 Hz.

A further temporary configuration (`250 Hz`, `Neon`) was also applied and read
back:

```text
05 0f 01 30 01 58 00 00 ff 02 05 01 8f 00 00
06 09 01 04 fb 00 00 00 00
```

`[3]=0x30` is Neon, `[9]=0x02` is 1 min sleep, `[10]=0x05` is 10 ms, and
`0x06` reads `04 fb` = 250 Hz. This completes the polling-rate set (125, 250,
500 and 1000 Hz) and the LED-mode set (Disabled, Breathing, Neon,
Color Breathing) as firmware-confirmed on hardware.

Finally the user's real saved configuration was re-applied with the helper
(`XDG_CONFIG_HOME` unset) and read back, restoring the original device state:

```text
04 38 01 00 00 3f 20 20 12 1c 38 4b 75 80 00 00 00 00 00 00 00 00 00 00 02 ...
05 0f 01 00 01 58 00 00 00 02 05 00 60 00 00
06 09 01 08 f7 00 00 00 00
```

Angle Snap off, Ripple Control off, `800, 1200, 2400, 3200, 5000, 21800` with
active stage 2, LED Disabled, sleep 1 min, deep sleep 5 min, key response
10 ms and 125 Hz — byte-for-byte what the user had before the tests.

The diagnostic tools must still be run sequentially: concurrent queries fight
over the single `0xA0` permission latch and corrupt each other's results. The
boundary failure earlier in this audit was a transient idle-radio condition,
not a protocol bug; retrying after physically waking the mouse succeeded on
the first attempt.

## Read-back correction (`0xA0` versus plain `GET_FEATURE`)

An earlier revision of this document correctly retracted the claim that a
plain `GET_FEATURE` proved stored device state: without Report `0xA0`,
`GET_FEATURE` on interface 2 returns a shared buffer/echo of the last transfer,
and never-written report IDs return identical bytes.

The actual firmware-state query requires the handshake:

1. `SET_FEATURE` Report `0xA0`: `[0xA0, target_id, target_len, 0x00, arg, 0, 0, 0]`
   (`arg = 1` for `0x04`, `0x05`, `0x06`; `arg = 0` for `0x0B`/`0x0C`).
2. Wait (`100 ms` wired / `500 ms` wireless in the reference) and call
   `GET_FEATURE(0xA0, 8)`; the reply must have `buf[0] == 0xA0` and
   `buf[1] == 0x01`.
3. Call `GET_FEATURE(target, target_len)`; the latch is consumed by the first
   `GET_FEATURE(0xA0)` read, so ready polling must not be repeated blindly.

This handshake was validated with both hidraw and libusb diagnostics and is
now what the application uses for post-write verification. Report `0x0C` alone
did not change the read-back of `0x04/0x05/0x06`; it is sent as the
profile-sync preamble because the reference full-profile path sends it before
the settings reports.

Note on Report `0x0B`: byte `[3]` was observed to vary with the current LED mode
(`0x30` Neon, `0x20` Breathing, `0x00` Off), for example
`0b 08 10 30 81 01 01 00` versus `0b 08 10 00 81 01 01 00`. It is therefore not
used as a stable firmware version indicator.

## Other verified system checks

### Device discovery and input nodes

`r1.hardware.probe` and the dev-only enumeration tool both report exactly one
device on this machine:

```text
Discovered 1 input device(s):
  /dev/input/mouse0 | 2.4G Wireless Device | VID:1d57 PID:fa60
Preferred input node: /dev/input/mouse0
```

The preferred-node logic resolves the input node to its USB parent and reports
the bus/address that matches `lsusb`. With `/dev/input/mouse*` nodes present the
default path is unchanged; the `/dev/input/event*` fallback (nodes tagged
`ID_INPUT_MOUSE`) was verified earlier by requesting it explicitly:

```text
mouse-only: 1   /dev/input/mouse0 | 2.4G Wireless Device | 1d57:fa60
with events: 2  /dev/input/event4 | 2.4G Wireless Device | 1d57:fa60
                /dev/input/mouse0 | 2.4G Wireless Device | 1d57:fa60
preferred(default): /dev/input/mouse0
```

### DPI codec equivalence

The algorithmic DPI codec was compared against the 320-entry step table used by
the legacy implementation for every value from 0 to 22500 DPI: **0 mismatches**.
The two apparent non-monotonic jumps (at 10010 and 20110 DPI) exist in the
hardware's own mapping and are therefore preserved.

### USB permissions

Non-root access was confirmed directly: opening the receiver's USB node
read-write as the normal desktop user succeeded, and `udevadm info` reports
`TAGS=:seat:uaccess:` on the USB node and HID nodes. The project udev rule is
shipped in the repository; a pre-existing `MODE="0666"` rule from another tool
is also active on this machine. `udevadm verify` passed for the rule file.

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
  applies saved settings to the device when the mouse is awake.
- `cmake --build build --target uninstall` removes every installed file and the
  directories it created, including empty parents such as
  `share/icons/hicolor/512x512`; directories still holding files from another
  package are preserved.
- A system-wide staging install (`-DCMAKE_INSTALL_PREFIX=/usr` with `DESTDIR`)
  places the two binaries in `/usr/bin`, the entry and 512×512 icon under
  `/usr/share`, and `99-attackshark-r1.rules` in `/usr/lib/udev/rules.d`. The
  udev rule is skipped for non-`/usr` prefixes; `-DR1_INSTALL_UDEV_RULES=ON`
  forces it.

### Connection loss / USB reset

The receiver can be reset through libusb without root. Re-run in an earlier
revision, after the device had re-enumerated:

```text
before: /dev/input/mouse0
usb 3/17 1d57:fa60
libusb_reset_device rc=0
after: /dev/input/mouse0 usb 3/17
battery after reconnect: avail=0 pct=-1
```

Discovery followed the device through the reset, the device node remained
usable for writes, and the configured state survived the reset (same power
session). `avail=0` meant the mouse was idle, not a reconnect failure.

### Concurrent USB access (GUI + headless helper)

The GUI refreshes the battery in a worker thread while the user can press
Apply, and the headless helper is a separate process writing the same
interface. Earlier measurements with the serialization fix in place:

```text
worker read: avail=1 pct=100
apply latency: 1064 ms (readDone=1)
main apply: rc=0 (OK)
```

Lock-file contention reported a clear busy result instead of colliding on the
USB interface:

```text
gui      wait=2000 -> -4 (Device busy — another Attack Shark tool is using
                     it, try again) in 2007 ms
headless wait=9000 -> -4 (Device busy — another Attack Shark tool is using
                     it, try again) in 9031 ms
```

The GUI no longer runs Apply on the window thread: `onApplyClicked` and
`onApplyProfileClicked` start a `QFutureWatcher<ApplyResult>` worker, disable
the Apply buttons, show a wait cursor, and display the success/error dialog
when the worker finishes. The helper waits up to 9 s for the cross-process
lock; the GUI worker uses the same bound without blocking the window.

The busy path was re-measured after that change by holding the lock file from
another process:

```text
$ flock -x /run/user/1000/attackshark-r1-1000-1d57-fa60.lock sleep 20 &
$ ./build/attackshark-r1-unofficial-apply
[attackshark-apply] Could not apply settings to /dev/input/mouse0:
  Device busy — another Attack Shark tool is using it, try again (-4)
rc=1   (9.08 s)
```

### GUI Apply click-through (real hardware, offscreen harness)

The Apply button was driven programmatically against the physical receiver by
a harness linked against the same `r1_ui`/`r1_hardware` libraries, with the
stored polling rate at 125 Hz and the UI asking for 250 Hz:

```text
mode=expect-failure
button disabled immediately: yes
button re-enabled: yes after 2921 ms
window-thread ticks while apply pending: 146
dialog: Error | Failed to apply settings to /dev/input/mouse0:
        Mouse did not acknowledge the settings — wake the mouse and try again.
settings file pollingRate=1 (250 Hz): no
```

This run happened while the mouse was asleep, so it is a genuine failure
path. It confirms on hardware that (a) the button is disabled for the whole
session, (b) the window thread keeps processing events (146 timer ticks during
the ~2.9 s apply) instead of freezing, (c) the specific ACK-timeout message is
shown, and (d) a failed apply does **not** persist the attempted value.

With the mouse awake the same harness reported the success path five times in a
row:

```text
dialog: Success | Settings applied to /dev/input/mouse0.   RESULT: PASS
dialog: Success | Settings applied to /dev/input/mouse0.   RESULT: PASS
dialog: Success | Settings applied to /dev/input/mouse0.   RESULT: PASS
dialog: Success | Settings applied to /dev/input/mouse0.   RESULT: PASS
dialog: Success | Settings applied to /dev/input/mouse0.   RESULT: PASS
```

The settings file was updated to `pollingRate=1` (250 Hz) only on success, and
an independent `0xA0` read-back afterwards matched the configuration the GUI had
just applied:

```text
04 38 01 01 01 3f 20 20 0e 15 2f 41 67 bc ...
05 0f 01 30 01 c8 00 00 ff 06 03 02 01 00 00
06 09 01 04 fb 00 00 00 00
```

Angle Snap and Ripple Control on, DPI `600, 900, 2000, 2800, 4400, 16000` with
active stage 4, Neon lighting, sleep 3 min, deep sleep 12 min, key response
6 ms and 250 Hz — exactly what the harness had selected.

Note on the very first "awake" attempt: it was answered with
`AcknowledgmentTimeout`. The receiver had just been woken physically and was
draining buffered `03 10 40 01 0a` battery frames, so it did not commit the
first write. Repeating the identical apply immediately afterwards succeeded,
and five consecutive GUI runs then passed. This is a wake-up transient of the
radio, not a protocol error — the retry/verification path reports it as a clear
timeout and leaves the stored configuration untouched instead of pretending
success.

### UI behaviour checked without the mouse

Three interface states were rendered and inspected on this machine (Wayland
and Xwayland produced identical output):

- **No device connected** — the device selector shows "No Attack Shark device
  found" in muted grey with no chevron, instead of a blank field, and the title
  bar reports **Battery Info unavailable** with an explanatory tooltip.
- **Apply in flight** — the ACK/read-back session takes ~1.7–2.9 s on hardware
  (four acknowledged writes plus three `0xA0` read-backs, plus retries when the
  radio is waking). The click-through harness above measured the Apply button
  disabled for the whole session while the window thread kept running, and the
  same button click completed successfully five times with the settings saved
  and the firmware read-back matching. Offscreen UI tests cover the controls,
  staged settings and responsive layout.
- **Button captions at every supported size** — 640×440 through 1920×1080: no
  caption is clipped, including "Cancel" on the Settings page. This is enforced
  by `r1.ui`.

## Battery telemetry

Battery reads are intermittent, tracking the device's own power state. While
the mouse was awake in an earlier revision, repeated reads were stable:

```text
20:28:51 Battery read: available=yes charging=no percent=100
20:28:54 Battery read: available=yes charging=no percent=100
20:28:58 Battery read: available=yes charging=no percent=100
```

While it was idle, the same command returned:

```text
Battery read: available=no charging=no percent=-1
```

A fresh configuration directory received `lastBatteryPercent=100` (written only
in the success branch) and the window rendered **Battery: 100%** at the same
time, so the decode-and-display path is real. The percentage has only ever been
observed at 100%; a charging transition and a discharge below 100% remain
**`NÃO VALIDADA`**. The UI keeps the last known value when a background read
fails, which is expected while the mouse sleeps.

## Manual procedures for the remaining pending checks

These cannot be automated from this machine: they need a human looking at the
mouse, an external measurement of the USB traffic, or hours of unattended
battery drain. Each procedure below is written so the result is unambiguous.

### Effective polling rate

Report-rate configuration is now acknowledged and read back by the firmware,
but the *effective* report rate was never measured externally. To measure it
without special hardware, count USB interrupt-IN packets from the mouse
endpoint while moving the pointer:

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
half of the "1000 Hz" rate, and both are close to the configured value. If the
counts are identical the setting is not taking effect, which is a bug worth
reporting.

### Physical effects of DPI, Angle Snap and Ripple Control

Firmware storage is now confirmed by ACK + `0xA0` read-back, but pointer
behaviour still needs observation:

1. Set a high DPI (1600+) so small movements are visible.
2. With Angle Snap **off**, draw a slow horizontal line in a paint program; the
   stroke should wobble vertically by a few pixels.
3. Turn Angle Snap **on**, apply, and repeat: the same stroke should be visibly
   straighter.
4. For Ripple Control, set a low DPI (400) and make short slow movements; with
   it on, small jitter should be damped compared with off.
5. Change DPI stages and the active stage, apply, and confirm the cursor speed
   changes at each stage.

### Key Response, Sleep and Deep Sleep timing

Firmware read-back matches the requested values, but timing effects still need
observation:

- Set Key Response to 4 ms and 50 ms and compare input latency if measurable.
- Set Sleep to 1 min and Deep Sleep to 1 min, leave the mouse idle, and observe
  when the LED/radio powers down and how it wakes.
- Use boundary DPI values (`10100`, `12000`, `12001`, `18000`, `22000`) in a
  fresh Apply and verify the read-back (`0x04[16..21]` mid flags and
  `0x04[6..7]` over-12k mask) plus cursor speed.

### LED modes

1. Cycle through Disabled, Breathing, Neon and Color Breathing and press Apply.
2. Confirm the mouse LED actually changes for each mode, and that Disabled turns
   the lighting off.
3. Confirm the setting survives unplugging and reconnecting the receiver.

### Power-cycle persistence

1. Apply a distinctive set of settings and confirm the `0xA0` read-back.
2. Unplug the receiver (or switch off the mouse's power switch if present).
3. Reconnect/power on, wait for wake, then read back through `0xA0` without
   pressing Apply. This distinguishes firmware retention across power loss from
   within-session state.

### Battery discharge and charging

The percentage has only ever been observed at 100%.

1. Unplug the charging cable and use the mouse normally until the title bar
   shows a value below 100%.
2. Note the percentage and elapsed time at 2–3 points to confirm the value
   decreases rather than staying pinned.
3. Plug the cable back in and confirm the UI switches to the charging state.
4. Confirm the tooltip keeps the last known percentage while the device is idle.

### Wired mode

Connect a wired `1d57:fa61` (or legacy `1d57:fa55`) device and run
`./build/tests/r1_hardware_probe --apply` with temporary settings. Confirm
`ApplyResult::Ok`, `0xA0` read-back matching, and the wired report lengths
(`0x04` 52 bytes, `0x05` 13 bytes, `0x06` 9 bytes, `0x0C` 6 bytes).

### Deliberate radio drop

1. With the app open and a device selected, switch the mouse off or move it out
   of range mid-session.
2. Confirm the UI reports the device as unavailable without crashing, and that
   the window stays responsive.
3. Power it back on and confirm the next manual refresh or the 60 s timer picks
   it up again.

## Capturing the official Windows software (fallback evidence)

All commands and fields used by this project are backed by public
reverse-engineering notes (`attack-shark-r1-rs`, `docs/protocol.md`) and by the
hardware read-backs above. If a firmware variant ever disagrees with those
notes, capture the vendor software instead of guessing:

1. On a Windows machine, install the official Attack Shark R1 software and
   USBPcap + Wireshark (or a hardware USB analyser if available).
2. Start the capture on the root hub/port the receiver is attached to, then
   open the vendor software and change exactly one setting at a time (one DPI
   stage, one polling rate, one LED mode, one toggle).
3. Press the vendor software's Apply/Save for that single change and stop the
   capture.
4. Filter `usb.src == "host"` and look at `USB control transfer` requests:
   - `bmRequestType 0x21`, `bRequest 0x09` (`SET_REPORT`) with `wValue 0x0300 |
     report_id` and `wIndex 2` is a feature write; its payload starts with the
     report ID.
   - `bmRequestType 0xA1`, `bRequest 0x01` (`GET_REPORT`) is a feature read.
5. Compare the captured payload byte-for-byte with the reports this project
   builds (`0x04` 56 bytes wireless / 52 wired, `0x05` 15/13, `0x06` 9, `0x0C`
   10/6, `0xA0` 8). Note any difference, the software version and the device
   firmware string (`0x0B`) in this document before changing code.

Do not derive values from a single capture without repeating it: confirm the
same report for at least two settings values so field offsets are unambiguous.

## Reproducing these checks

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure       # hardware test skips if absent
./build/tests/r1_hardware_probe                  # read-only probe
./build/tests/r1_hardware_probe --apply          # writes saved settings
```
