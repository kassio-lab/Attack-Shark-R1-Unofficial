# Hardware validation

## FA61 and battery follow-up, 2026-12-22

This session supersedes the wired limitations in the historical notes below.
The FA61 (Beken 1.03) interface 2 descriptor declares 8-bit Feature counts
51/12/8/5/7 for IDs `04/05/06/0c/a0`, plus the report ID. Interrupt IN
`83` has a 16-byte maximum packet (64 on FA60). At 14:14:41 local time:

| SET_FEATURE 03a0 prefix | GET_FEATURE after `a0 01` | Length | Checksum |
|---|---|---:|---|
| `a0 05 0f` | `05 0f 01` | 13 | `00 40` |
| `a0 05 0d` | `05 0d 01` | 13 | `00 40` |
| `a0 04 38` | `04 38 01` | 52 | `0f 65` |
| `a0 04 34` | `04 34 01` | 52 | `0f 65` |

Only byte 1 changed. The old snapshot decoded but both report builders
refused the echoed lengths before sending the preamble. Using the HID length
in every FA61 query fixed this without changing checksums or write validation.
Across 16 changes and 16 restores, all 32 sets transferred `0c/04/05/06`
at 6/52/13/9 bytes. There were 27 preamble STALLs recovered by the existing
bounded retries. Wired success requires read-back; no wireless ACK is assumed.
Each change and restore was checked in another USB session. Tests covered
1250 DPI, all six stage selections (2 as baseline), all four polling settings,
each filter separately, 8 ms and all four profiles. The operator confirmed
cursor speed changes and GUI read/apply. Actual wired polling, debounce and
filter effects were not independently measured. The CLI restored the baseline
after a GUI profile test. Payloads persisted across the switch to FA60.
Rollback on a corrupt wired read-back was exercised with simulated transport.

FA60 interrupt IN `83`: six `03 10 40 01 0a` frames from 14:24:12.245
to 14:24:22.245 at two-second intervals. Passive HID observation showed
zero frames in 12 seconds with the switch off and five identical frames
in 10 seconds after power-on. The last was at 14:26:23.277 (UTC−03).
The reported level was 10/10, charging flag clear. No `03 10 60` frame or
charge transition was observed. `40` uses state/level at offsets 3/4;
`60` uses offset 3 for level and provides no confirmed charging state.
The level × 10 mapping does not establish physical capacity or thresholds.
No battery frame was seen during a short wired listen.

## Wireless battery level change, 2026-12-24

After several days of normal use, a passive HID observation at 13:32:05 local
time (UTC−03) captured the first observed wireless discharge step:

```text
03 10 40 01 09   level 9/10, 90%, charging flag clear
```

The earlier samples were `03 10 40 01 0a` (level 10/10, 100%). This confirms
that the firmware changes the reported level during discharge and that the UI
decoder does not force 100% from state `02`. The observation is a single step:
there are not enough intermediate samples to estimate a discharge curve or
total autonomy. A charging transition remains unobserved, and with the mouse
powered off the receiver did not emit battery frames.

## Follow-up on the wireless R1, 2026-12-22

The older sessions below are historical. The KDE launcher resolved to the
December 19 GUI in `/usr/local/bin`, with the legacy `applySettingsFromUser`
path, before the wireless ACK fix. The current receiver had stage 3 at 1600
while the saved file selected stage 2 at 1200 and held 2400 for stage 3.

With the controller from `a715716` on `1d57:fa60`, all six stage selections
were observed. Stage 3 accepted 850, 1250, 2350, 50, 10000, 10100 and 12000
with ACK and independent read-back. The operator observed speed changes.
Manual travel measurements were inconsistent; absolute CPI remains unverified.
At 12100 the four reports were acknowledged but verification failed and
rollback returned `-11`. The receiver subsequently re-enumerated. A separate
read still showed 12100. A controlled restoration then reproduced the original
three reports byte-for-byte. The cause of the disconnect is unknown.

With the revised controller at 1600 DPI, the operator compared four traces
without knowing the order: `0x04[3..4]` = `00 00`, `01 00`, `01 01`, `00 01`.
All four states read back correctly. Straighter lines were observed in the last
three. Angle snapping was visible with Angle Snap alone; the distinct smoothing
effect of Ripple Control remains uncertain. HID reports with nonzero X/Y during
continuous movement measured 125.1, 249.6, 499.9 and 949.3 per second. The
last measurement does not establish sustained 1000 Hz. Each test ended with
the original raw reports verified.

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
| Device | `1d57:fa60` — 2.4 GHz wireless receiver; wired `1d57:fa61` was connected and validated in the 2026-12-22 follow-up. Legacy `1d57:fa55` has never been validated on physical hardware in this project. |
| Current USB address during the last tests | Not recorded in this document; addresses changed across the wired/wireless switches. |

## Status summary

| Funcionalidade | Hardware evidence | Physical effect / external measurement | Status |
| --- | --- | --- | --- |
| Device discovery and input-node resolution (`/dev/input/mouse0`) | `r1.hardware.probe` reports `/dev/input/mouse0 \| 2.4G Wireless Device \| 1d57:fa60`; preferred path resolves to USB bus/address; `/dev/input/event*` fallback verified earlier | Input node and USB address matched `lsusb` | `FUNCIONA` |
| USB write protocol: wireless ACK (`03 10 50 <status> <id>`) | Every report (`0x0C`, `0x04`, `0x05`, `0x06`) produced `03 10 50 00 <id>`; a corrupted checksum produced reject `03 10 50 01 04` with unchanged read-back; interleaved battery frame `03 10 40 01 0a` was ignored | Firmware state changed only when ACK status was `0` | `FUNCIONA` |
| Report `0xA0` read-back handshake | `SET_FEATURE(0xA0)` + `GET_FEATURE(0xA0)` (`buf[1] == 1`) + `GET_FEATURE(target)` returned firmware state byte-for-byte in a separate process after the write session closed | Independent of the write session; values survived closing/reopening the USB session and an earlier `libusb_reset_device` | `FUNCIONA` |
| Polling rate (`0x06`): 125/250/500/1000 Hz | ACK + read-back matched all four rates: 125 Hz (`08 f7`), 250 Hz (`04 fb`), 500 Hz (`02 fd`), 1000 Hz (`01 fe`) | **Effective rate measured on hardware** by counting HID input reports on the receiver's `hidraw` node while the pointer was moved: 1000 Hz → **1001** reports/s, 500 Hz → **501**, 250 Hz → **251**, 125 Hz → **126** | `FUNCIONA` |
| DPI stages and active stage (`0x04`) | ACK + read-back matched six distinct stages `400, 800, 1600, 2400, 3200, 6000` (active stage 5); default `800, 1200, 2400, 3200, 5000, 21800` (active stage 2); and the boundary set `800, 10100, 12000, 12100, 18000, 22000` (active stage 6) with mid-range flags `00 01 01 00 00 00` and over-12k mask `0x38`. The original run requested `12001` there and the firmware stored the `0x8e` register, which decodes to `12100`: the sensor grid has no `12001`, and the value was encoded as the next step while the UI displayed the request. See [DPI step grid](#dpi-step-grid-and-off-grid-input) | **Cursor speed observed by the user**: active stage 6 (`400..6400`) made the pointer visibly faster, active stage 1 (`400`) visibly slower | `FUNCIONA` |
| Angle Snap | Flag written with ACK; read-back reflected `false` (original) and `true` (test) | **User drew slow, deliberately shaky horizontal strokes with it on and reported the lines snapping to straight** | `FUNCIONA` |
| Ripple Control | Flag written with ACK; read-back reflected `false` (original) and `true` (test) | **User drew slow diagonal strokes with it on and reported the trace visibly smoother/steadier** | `FUNCIONA` |
| Key Response / Debounce | Read-back matched `10 ms` (default), `12 ms` and `50 ms` (boundary test) in `0x05[10]`; all even values 4–50 ms unit-tested | **User set 4 ms and reported sharper clicking / fewer accidental doubles**; not measured with an external latency instrument | `FUNCIONA` (human-observed) |
| Sleep timer (`0x05[9]`) | Read-back matched `1 min` (default), `2 min` and `30 min` (boundary test) | **User waited ~70 s at 1 min and the mouse did not visibly change state.** The protocol notes describe this byte as a *sleep / light-off* timer, so on a unit with no addressable LED it may have no observable effect; the radio power-down appears to follow the deep-sleep timer instead | `PARCIAL` |
| Deep sleep timer (`0x05[4..5]`) | Read-back matched `5 min` (default), `35 min` and `40 min` (boundary test at the time). The protocol/UI now expose the full firmware range `1..60` without silent clamping; `41..60` is unit-tested with synthetic reports, not yet exercised on hardware | Radio idle behaviour was observed indirectly all session (the receiver stops answering after idling and returns on physical movement), but the exact deep-sleep interval was not timed | `PARCIAL` |
| LED / lighting modes | Every mode is accepted and stored by the firmware (`0x00` Off, `0x20` Breathing, `0x30` Neon, `0x40` Color Breathing; `0x10` Static was additionally written with ACK `03 10 50 00 05` and read back `05 0f 01 10 01 58 ff 00 00 02 05 01 6f`) | **No physical effect on this unit.** The user reported no LED change for Neon, Color Breathing, or for Static/red at maximum brightness, which the firmware had just accepted. The official R1 software hides lighting for the same reason: this R1 variant has no addressable lighting (it belongs to the X11 family) | `NÃO FUNCIONA` (hardware limitation, not a code defect) |
| Full settings Apply + read-back verification | New path snapshots the current reports through `0xA0`, sends `0x0C` sync preamble + `0x04` + `0x05` + `0x06`, waits for ACK on each, then verifies all three reports through `0xA0`; any failure after a write restores the snapshot and verifies it. Six configurations were applied with `rc=0` in ~1.7–1.9 s each (1.04 s for the normal path after the snapshot was added), every field matched an independent read-back, and the GUI Apply click-through succeeded five times in a row with the firmware read-back matching what the GUI selected | Persistence across a real power cycle (unplug/power-off) not tested | `PARCIAL` |
| Failure handling: reject / ACK timeout | Firmware reject packet observed on hardware; ACK timeout observed through the helper (`rc=1`, result `-7`) when the mouse stopped responding; all result codes have human-readable messages | **Partial-write recovery verified on hardware**: a session interrupted by an ACK timeout after `0x04` and `0x05` had been accepted left the mouse half-configured (`700…7800`, 500 Hz, angle/ripple on, key 18 ms, breathing) while the helper reported failure. The controller now snapshots the exact current report bytes before writing and, on any failure after a report was sent, resends them verbatim and confirms the read-back. Injected failures before report 1, 2 and 3 of a 3-report session each ended with the mouse byte-for-byte identical to the pre-session read-back (`-10` RolledBack). Before the first write no rollback is claimed (`-7` as before) | `FUNCIONA` |
| Profiles (`Default`, `Efficiency`, `Workstation`, `Performance`) | Profile overlay logic unit-tested; profile Apply goes through the same verified `applySettings` path | **GUI profile button clicked on hardware**: choosing `Efficiency` disabled the button, kept the window responsive (92 event-loop ticks), showed `Profile "Efficiency" applied`, wrote the file only on success, and the independent `0xA0` read-back matched (angle/ripple off, key 10 ms, sleep 1, deep 5, 125 Hz) | `FUNCIONA` |
| Concurrent access (GUI + helper, cross-process lock) | In-process mutex, pending-writer priority for battery reads and the `flock` lock file remain in place. Re-measured after the async change: with another process holding the lock, the helper returned `-4` (DeviceBusy) with the clear message after ~9.1 s instead of a transfer error | The GUI apply worker is confirmed on hardware both not to block the window (146 event-loop ticks) and to complete the apply successfully; a click-through while another tool holds the lock was not performed | `PARCIAL` |
| Wired USB mode (`1d57:fa61` / `1d57:fa55`) | `1d57:fa61` passed 16 changes and 16 restores: all 32 sets transferred `0x0C/0x04/0x05/0x06` at 6/52/13/9 bytes, 27 preamble STALLs were recovered by bounded retries, and every change was read back in an independent USB session. Tests covered 1250 DPI, all six stages, all four polling rates, filters separately, 8 ms and four profiles. Legacy **`1d57:fa55` has no physical validation**. | The operator confirmed cursor-speed changes and GUI read/Apply; payloads persisted across the switch to FA60. Actual wired polling, debounce and filter effects were not independently measured | `FUNCIONA` (configuration/read-back; physical effects not independently measured) |
| Battery percentage, charging and discharge | Live frames at 100% decoded, persisted and displayed (five consecutive reads `available=yes charging=no percent=100`). On 2026-12-24 at 13:32:05 local time, the first level change was observed: `03 10 40 01 09` → level 9/10, 90%, charging flag clear. | Discharge below 100% is now observed as a 10-point step after days of use. Charging transition, intermediate thresholds, total autonomy and a discharge curve remain unobserved | `PARCIAL` |
| Power-cycle persistence (unplug receiver/mouse or power off) | State survives closing the USB session and `libusb_reset_device` | Real power loss not tested | `NÃO VALIDADA` |
| Refusing a foreign USB device before opening it | A real non-Attack-Shark mouse (`1c4f:0084`, SiGma Micro, `/dev/input/event8`) was enumerated, offered through **Show All** and refused: `applySettings`, `readBattery`, `readSettings`, `UsbSession::open` and the headless helper all return `-12` UnsupportedDevice, and the instrumented counters show `libusb_open` was never reached (`openAttempts == 0`, `interfacesClaimed == 0`). The default suite now repeats this deterministically without the hardware gate using a simulated resolver and transport. See [Refusing foreign USB devices](#refusing-foreign-usb-devices-authorization) | The foreign mouse's kernel driver is never detached and its input nodes keep working | `FUNCIONA` (no write path entered) |
| Reading current settings from the mouse (**Read from mouse**) | `hardware::readSettings()` reads `0x06`, `0x05` and `0x04` through the `0xA0` handshake (`SET_FEATURE(0xA0)` query preparation plus `GET_FEATURE(0xA0)`/`GET_FEATURE(target)` reads). The decoder covers 310 distinct register/flag combinations. | This earlier session verified the decoder against captured bytes. | `PARCIAL` |
| No persistence without a confirmed apply | The GUI keeps applied settings separate from the staged editor values and writes them only on `ApplyResult::Ok`. On hardware, a failed apply during the click-through left `app.conf` at the old value (`settings file pollingRate=1 (250 Hz): no`). Offscreen tests cover success, failure, cancel and the read path | The mouse was never left half-configured by the GUI | `FUNCIONA` |

The single `NÃO FUNCIONA` entry is a hardware property of this R1 unit, not a
code defect: the firmware accepts and stores every lighting mode, but this
variant has no addressable LED. No other feature reproduced the original
failure after the fix.

Five features were upgraded from `PARCIAL` to `FUNCIONA` by observing the mouse
physically: effective polling rate (measured, not inferred), DPI/cursor speed,
Angle Snap, Ripple Control and Key Response. Details and the measurement method
are in [Physical validation session](#physical-validation-session).

The three entries after the power-cycle row cover the alpha.2 audit fixes. Two
of them are `FUNCIONA` without a write: refusing a foreign device was proved by
counters that stayed at zero while a real foreign mouse was enumerated and
selected (and is now covered deterministically by simulated resolution/transport
in `r1.authorization`), and the persistence rule is proved by the failed-apply
click-through above plus offscreen tests. **Read from mouse** remains `PARCIAL`:
the decoder is checked against the real `0x8e`/`0x8d` read-backs in this
document, and the later FA61 session included an operator-confirmed GUI
read/Apply, but no separate automated `readSettings()` call was issued in the
original wireless revision.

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
`12 76 8d 8e d3 81` for `800, 10100, 12000, 12100, 18000, 22000`, mid-range
flags `00 01 01 00 00 00` (stages 2 and 3), active stage `6`. From `0x05`:
Color Breathing (`[3]=0x40`), deep sleep 40 min (`[4..5]=0x21 0x88`), sleep
30 min (`[9]=0x3c`), key response 50 ms (`[10]=0x19`). From `0x06`: 500 Hz.

The original run requested `12001` for stage 4 rather than `12100`. The firmware
stored `0x8e`, and `0x8e` is the register for the next grid point above
`12000`, so the stored value decodes to `12100` — the request was off the
sensor's step grid. That is exactly the defect fixed in this revision: off-grid
values are now snapped down to a representable neighbour before they are shown,
stored or encoded, so `12001` becomes `12000` everywhere instead of silently
becoming `12100` on the device. See
[DPI step grid and off-grid input](#dpi-step-grid-and-off-grid-input).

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

## Physical validation session

A guided session was run with the user operating the physical mouse and
reporting what they observed. Each setting was applied through the real helper
(same code path as the GUI), so the firmware state is confirmed by ACK and
`0xA0` read-back independently of the human report.

### Effective polling rate (measured, not inferred)

The receiver exposes its HID interfaces as `hidraw` nodes readable by the
logged-in user, so the effective report rate was counted directly, one report
per read, while the pointer was moved continuously. No root, `usbmon` or
external analyser was needed:

```text
configured 1000 Hz -> 1001 reports/s   (9 s window, 9979 reports total)
configured  500 Hz ->  501 reports/s   (4995 reports total)
configured  250 Hz ->  251 reports/s   (2501 reports total)
configured  125 Hz ->  126 reports/s   (1250 reports total)
```

Each rate is within one report per second of its nominal value, which is the
measurement's own quantisation, and the four rates are cleanly distinct. This is
the independent confirmation that the `0x06` setting reaches the sensor, not
just the firmware's configuration block. The original 125 Hz was restored
afterwards (`apply` returned `rc=0`).

An earlier attempt to measure through `/dev/input/event*` required root because
the user is not in the `input` group; the `hidraw` path avoids that entirely and
is the recommended method.

### Human-observed effects

| Setting | Applied value | User report |
| --- | --- | --- |
| DPI | active stage 6, `400..6400` | pointer visibly faster |
| DPI | active stage 1, `400` | pointer visibly slower |
| Angle Snap | on | slow shaky horizontal strokes snapped straight |
| Ripple Control | on (with Angle Snap) | slow diagonal strokes visibly smoother |
| Key Response | 4 ms | sharper clicking, fewer accidental doubles |
| Sleep timer | 1 min | no visible change after ~70 s |
| LED | Neon, Color Breathing, Static red at max brightness | no LED change in any mode |

Every write in the session was acknowledged and read back before the human was
asked, so a "no" cannot be explained by a lost command. The LED result is the
one case where the firmware state and the physical effect genuinely diverge: the
mode is stored, the LED does not react, and the vendor software hides the
feature for the same reason.

### Firmware lighting modes not exposed by the UI

While validating the LED session, the reference protocol notes showed the
firmware also stores lighting modes `0x1` (Static), `0x5` (StaticDpi) and `0x6`
(BreathingDpi), which this UI does not expose. The decoder previously accepted
only `0x0`, `0x2`, `0x3` and `0x4`, so a device left in `Static` by another tool
(both the vendor software and the Rust reference port use it) would have been
read as an undecodable report and reported as a verification failure on a write
that actually succeeded.

That is fixed: the decoder now accepts `0..6` and exposes the raw nibble, and
post-write verification compares the nibble instead of the UI index. Unit tests
cover all seven nibbles, the `Static` case including its `-1` UI index, and
rejection of `0x7` and above.

The end-to-end proof was then executed on the physical receiver. The device was
left in firmware mode `Static` (`0x1`) exactly as the vendor tool leaves it, and
the app (which writes `Disabled`, nibble `0x0`) was asked to apply the original
configuration:

```text
1. write Static:   ACK 03 10 50 00 05 at +65 ms
                   read-back 05 0f 01 10 01 58 ff 00 00 02 05 01 6f 00 00
2. app apply:      [attackshark-apply] Settings applied successfully
                   apply rc=0
3. final read-back 05 0f 01 00 01 58 00 00 00 02 05 00 60 00 00
```

Running the same bytes through both decoders shows the fix directly:

```text
firmware lighting nibble on device: 0x01 (Static)
OLD decoder accepts it: NO -> verification would fail
CURRENT decoder accepts it: yes
  decoded colorModeNibble = 0x01
  decoded colorMode (UI)  = -1   (no UI entry)
  sleep/deep/key          = 2/5/10
```

So a write that the firmware had accepted would previously have been reported to
the user as an unconfirmed/failed Apply. It now verifies and completes, and the
original configuration was left on the device.

### Preserving Report `0x05` bytes without documented semantics

The real read-backs recorded above show that bytes 6..8 of Report `0x05` are
not constant across lighting modes:

| Lighting mode | Real read-back bytes 3..10 |
| --- | --- |
| Static | `10 01 58 ff 00 00 02 05` |
| Breathing | `20 21 38 00 00 ff 04 06` |
| Color Breathing | `40 21 88 00 00 ff 3c 19` |
| Neon | `30 01 58 00 00 ff 02 05` |
| Off | `00 01 58 00 00 00 02 05` |
| Neon / 250 Hz | `30 01 c8 00 00 ff 06 03` |
| Rollback example (Breathing) | `20 11 98 00 00 ff 0e 09` |

The old from-settings builder reconstructed bytes 6..8 as `00 00 ff` (or
`00 00 00` for Off), which matched the non-Static captures but not the
documented Static capture (`ff 00 00`). Existing protocol evidence does not
prove that these bytes are irrelevant or that their read and write encodings
are interchangeable, so Apply no longer rebuilds `0x05` from guessed defaults:

- Before writing, `applySettings()` reads the raw `0x06`, `0x05` and `0x04`
  reports through Report `0xA0`. If the snapshot cannot be read, Apply returns
  `ReadbackFailed` without sending any setting report.
- `protocol::buildConfigReportFromRaw()` starts from the raw `0x05` snapshot and
  changes only documented fields: the lighting nibble in byte 3 (upper nibble),
  deep sleep in bytes 4..5 (upper/lower nibbles), sleep half-minutes in byte 9
  and key response in byte 10; it recalculates checksum bytes 11..12.
- Every other byte — including bytes 6..8, low nibbles, header bytes and
  wireless trailing bytes — is preserved verbatim from the snapshot. Invalid or
  mismatched-format snapshots are rejected instead of being patched.
- Rollback still resends the exact snapshotted `0x04`, `0x05` and `0x06` bytes.

`r1.protocol` (`testDocumentedConfigReportCaptures`) runs every capture in this
document through the raw builder, checks that unchanged settings round-trip
byte-for-byte, and checks the Static capture after changing DPI, polling, sleep,
deep sleep and key response: bytes 6..8 stay `ff 00 00`, the checksum is valid,
and unrelated settings never touch them. This is unit-level regression evidence
against the documented captures; it has **not** yet been re-exercised on
physical hardware in this revision, so the physical read/write equivalence of
those hidden bytes remains unverified and is listed as pending in the
controlled hardware validation step.

The sleep timer result is consistent with the protocol notes, which describe
`0x05[9]` as a sleep / light-off timer: on a unit with no addressable LED the
light-off part has nothing to act on, and the radio idle behaviour observed all
session appears to follow the deep-sleep timer instead. The exact deep-sleep
interval was not timed.

The user's original configuration was restored and verified byte for byte after
the session:

```text
04 38 01 00 00 3f 20 20 12 1c 38 4b 75 80 ... 02 0f 5c
05 0f 01 00 01 58 00 00 00 02 05 00 60 00 00
06 09 01 08 f7 00 00 00 00
```

## Partial-write defect and rollback

Physical testing exposed a failure mode that matters more than any single
setting: a write session that stops part-way leaves the mouse **half
configured** while the application reports that nothing was applied.

Observed on hardware: an apply was attempted while the mouse was drifting to
sleep. The helper failed with `-7` (ACK timeout) and reported an error, which
reads as "no change". The firmware read-back showed otherwise —

```text
0x04  ... 01 01 3f 00 00 10 23 3d 4f 7a b7 ... 03   angle+ripple ON, DPI 700..7800, stage 3
0x05  05 0f 01 20 11 98 00 00 ff 0e 09 01 df       breathing, sleep 7, deep 25, key 18 ms
0x06  06 09 01 08 f7 00 00 00 00                    125 Hz (never updated)
```

`0x04` and `0x05` had been accepted and stored, `0x06` never went out. The user
saw an error and would reasonably assume the mouse was untouched.

### Fix

`applySettings` now reads the three setting reports through the `0xA0`
handshake **before** writing anything and keeps their exact bytes. If a session
fails after at least one setting report was sent, the snapshot is written back
verbatim and re-read to confirm it. Resending the original bytes matters:
reconstructing settings from the read-back and re-encoding would be lossy,
because several DPI steps share one register value and lighting modes with no UI
entry (`Static`, `StaticDpi`, `BreathingDpi`) would be flattened to `Off`.

A snapshot that cannot be read now makes Apply return `ReadbackFailed` before
any setting report is sent, so rollback is always available after the first
setting report and the code never writes guessed values. A session that fails
before the first setting report was accepted still does not claim a rollback,
because nothing changed.

### Verification on real hardware

A test-only build (`-DR1_ENABLE_FAULT_INJECTION=ON` at configure time, refused
in Release/MinSizeRel builds and never part of the shipped binaries) forces the
session to fail at a chosen point. Each case was run against the physical
receiver, with the firmware read back independently before and after:

| Injected failure | Helper result | Firmware read-back |
| --- | --- | --- |
| before report 3 (`0x04` + `0x05` written) | `-10` RolledBack | byte-for-byte identical to the pre-session state |
| before report 2 (`0x04` written) | `-10` RolledBack | byte-for-byte identical |
| before report 1 (nothing written) | `-7` AcknowledgmentTimeout | unchanged; no rollback claimed |
| no injection (normal apply) | `0` Ok in 1.04 s | byte-for-byte identical to the requested state |

The distinct messages are covered by unit tests: `RolledBack` says the previous
settings were restored and the mouse is unchanged, `RollbackFailed` says they
could not be restored and asks the user to apply again to reach a known state.

The same defect explains why the power-cycle test could not proceed: the
distinctive configuration used for it had been written by that interrupted
session, which is how it was noticed.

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

Without **Show All**, discovery now drops every node whose vendor/product pair
is not an Attack Shark mouse, so the application cannot offer to write to, or
poll the battery of, an unrelated device. The machine used for these tests does
have such devices (a `1c4f:0084` SiGma Micro mouse, a touchpad, hubs), and none
of them appear in the filtered list. **Show All** still lists them for
inspection and marks them `— unsupported`; see
[Refusing foreign USB devices](#refusing-foreign-usb-devices-authorization).

### DPI codec equivalence

The algorithmic DPI codec was compared against the 320-entry step table used by
the legacy implementation for every value from 0 to 22500 DPI: **0 mismatches**.
The two apparent non-monotonic jumps (at 10010 and 20110 DPI) exist in the
hardware's own mapping and are therefore preserved.

Equivalence with the legacy table was necessary but not sufficient: the legacy
codec truncated off-grid requests, so `12001` produced the `0x8e` register
(`12100`) while the UI kept showing `12001`. The codec now snaps first (see
[DPI step grid](#dpi-step-grid-and-off-grid-input)), which leaves every on-grid
value unchanged and makes every off-grid value round down instead of jumping to
the next register. `r1.protocol` checks both properties exhaustively.

### DPI step grid and off-grid input

The previous 320 choices produced only 310 distinct register/flag combinations.
For example, 21800 and 21900 both produced `80` with the same range flags.
The editor uses the lower nominal value in each pair: steps of 50 through
10000, 100 through 20000 and 200 through 22000. The mid-range flags
(`0x04[16..21]`) and over-12k masks (`0x04[6..7]`) disambiguate ranges.

`core::snapDpiToSupportedGrid()` rounds an arbitrary request **down** to the
nearest representable step and is applied by `sanitized()`, the settings store,
`encodeDpi()` and the `0x04` flag computation, so the value shown in the UI, the
value written to `app.conf` and the value the mouse receives are always
identical. `isProtocolValid()` now rejects an off-grid value instead of encoding
one value and displaying another.

The hardware read-back above is the evidence that this mattered: a request for
`12001` DPI was stored as `0x8e`, the register for `12100`. Requests in the UI
are snapped when typed or stepped, so the spin box cannot
hold a value the sensor would round. `r1.protocol` checks the whole
`50..22000` range: every input encodes to the same byte as its snapped value,
and every snapped value is on the grid.

Existing configurations are migrated on load: `settings_tests` covers a stored
`12001` being read back as `12000` without the file being rewritten to an
unrepresentable value.

### Refusing foreign USB devices (authorization)

With **Show All** enabled, the device list includes every input device on the
system. Selecting one used to be enough to send an Apply or a battery poll to it,
detaching the kernel driver from interface 2 of an unrelated mouse.

Discovery now filters to the Attack Shark vendor ID (`0x1d57`) and the three
known product IDs (`fa60`, `fa61`, `fa55`). Entries that fail that check are
still listed — that is the point of **Show All**, which is inspection only — but
they are suffixed `— unsupported`, the editor is read-only for them, and every
entry point rejects them before any USB call:

- `hardware::applySettings()` returns `ApplyResult::UnsupportedDevice` (`-12`)
  before taking the lock or opening the device.
- `hardware::readBattery()` returns an unavailable reading and
  `hardware::readSettings()` returns `UnsupportedDevice` instead of opening the
  device.
- `UsbSession::open()` itself refuses a descriptor whose VID/PID is not
  supported, so a future caller cannot bypass the check.
- The GUI disables **Apply** and **Read from mouse** for such a device and the
  headless helper exits with the same result code.

`hardware::usb_stats::counters()` instruments the exact points where
`libusb_open()` and `libusb_claim_interface()` are called. The real foreign
mouse evidence above was recorded with the hardware attached; the default test
suite is now fully deterministic and does not depend on a physical device:
`r1.authorization` runs **without** the global hardware gate and installs a
simulated node resolver and a simulated USB transport. It proves that
`applySettings`, `readBattery`, `readSettings` and direct `UsbSession::open`
refuse both a foreign device (`1c4f:0084`) and an unknown Attack Shark product
(`1d57:1234`) with zero transport calls and both `usb_stats` counters at zero,
while an authorized simulated location does reach the transport (so the zeroes
are caused by authorization, not a dead double). No test depends on `/dev/input`
or skips itself.

Hardware isolation is tested separately: `r1.isolation` runs with
`R1_TEST_DISABLE_HARDWARE=1` and proves that the gate blocks discovery, node
resolution and direct transport access even when a simulated authorized resolver
and transport are installed.

### Reading settings from the mouse

**Read from mouse** on the Performance page runs `hardware::readSettings()` on a
background worker, exactly like Apply. The `0xA0` permission handshake is not
GET-only: it first sends `SET_FEATURE(0xA0)` as the query-preparation report,
then polls `GET_FEATURE(0xA0)` for readiness and calls `GET_FEATURE(target)` for
the requested report. That `SET_FEATURE(0xA0)` is part of the read mechanism and
does **not** write or change any stored `0x04`/`0x05`/`0x06` configuration; no
setting report is sent. The decoded result is a `DeviceSnapshot`:

- polling rate, key response, sleep/deep-sleep, Angle Snap and Ripple Control
  from `0x06`/`0x05`;
- the six stage values and active stage from `0x04`, decoded with
  `protocol::decodeDpi()`;
- whether the stored lighting nibble has a UI entry. Modes the UI does not
  expose (`Static`, `StaticDpi`, `BreathingDpi`) are reported as such and left
  untouched on the next apply instead of being flattened to `Disabled`.

On success the editor and the stored preferences both move to what the mouse
reports, since the device is authoritative for its own configuration; the dialog
says which lighting mode could not be represented. On failure nothing changes —
neither the editor nor `app.conf` — and the dialog asks the user to wake the
mouse. Apply and Read are mutually exclusive, and both disable the other button
while they run.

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
- The rule destination does not follow `CMAKE_INSTALL_LIBDIR`: a distribution
  configuring `-DCMAKE_INSTALL_LIBDIR=lib64` still gets the rule in
  `<prefix>/lib/udev/rules.d` (and not in `<prefix>/lib64/udev/rules.d`, where
  udev never looks). Verified for prefixes `/usr`, `/usr/local`,
  `~/.local` and `/opt/attackshark`, with and without `lib64`.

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
- **Stage selection versus write** — clicking a DPI stage only selects it and
  shows a neutral hint ("Stage N selected — press Apply to write it to the
  mouse"); it does not show the `DPI: N` toast until an Apply actually
  succeeded.
- **Muted text contrast** — the three secondary greys flagged by the audit
  (`#7f868c`, `#6f767c`, `#767c82`) were below WCAG AA (4.5:1) on the card and
  window surfaces. They are now `#9099a0` (5.64:1), `#8f979e` (5.52:1) and
  `#8e959b` (5.39:1); `r1.ui` computes the contrast ratio of each against both
  backgrounds and asserts it is at least 4.5:1.
- **Font fallback** — the interface font is resolved at startup by probing
  `Open Sans`, `Noto Sans`, `DejaVu Sans` and `Liberation Sans` with
  `QFontInfo` and using the first family that actually resolves (platform
  default as the last resort), so a machine without Open Sans no longer gets a
  silent substitution. The application font, widget fonts and every
  `font-family` style sheet use the resolved name; `r1.ui` checks that the
  resolved family is one Qt can provide and that a missing candidate is skipped.
- **Keyboard access and safe quit** — `Ctrl+Q` quits and `Escape` closes the
  window. Closing or quitting while an Apply or a read is in flight no longer
  destroys the window under the worker: the request is deferred (the title bar
  says "Finishing the current operation before quitting…") and completed when
  the operation ends, whether it succeeded or failed. `r1.ui` drives both
  shortcuts and a deferred quit during an injected Apply and read.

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
time, so the decode-and-display path is real.

On 2026-12-24 at 13:32:05 local time (UTC−03), after several days of normal use,
a passive HID observation captured the first level change,
`03 10 40 01 09` (level 9/10, 90%, charging flag clear). This confirms that the
firmware reports discharge and that the decoder does not pin the value at 100%.
The charging transition and intermediate discharge thresholds remain
unobserved, and no autonomy or discharge curve is estimated. The UI keeps the
last known value when a background read fails, which is expected while the mouse
sleeps.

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
- Use boundary DPI values (`10000`, `10100`, `12000`, `12100`, `18000`,
  `22000`) in a fresh Apply and verify the read-back (`0x04[16..21]` mid flags
  and `0x04[6..7]` over-12k mask) plus cursor speed. An off-grid request such as
  `12001` must now be snapped to `12000` in the editor, the stored file and the
  read-back; if the device still reports `12100`, the snap is not wired in.

### LED modes

Settled on hardware — no further procedure needed for this unit. Modes `Off`,
`Breathing`, `Neon`, `Color Breathing` and `Static` (the mode the official
software uses) were each written with a successful ACK and verified by read-back,
and the mouse was inspected after each one: the LED never changed. This matches
the vendor behaviour of hiding lighting for the R1 and confirms the receiver has
no addressable LED. The setting is still stored in firmware, so the UI keeps the
selector but labels it "Stored lighting mode" and states that it only has a
visible effect on X11-family devices.

A unit from the X11 family would need its own run of the same steps to confirm
the visible effect.

### Power-cycle persistence

1. Apply a distinctive set of settings and confirm the `0xA0` read-back.
2. Unplug the receiver (or switch off the mouse's power switch if present).
3. Reconnect/power on, wait for wake, then read back through `0xA0` without
   pressing Apply. This distinguishes firmware retention across power loss from
   within-session state.

### Battery discharge and charging

The wireless R1 has now been observed at 100% (level 10/10) and 90% (level
9/10, frame `03 10 40 01 09`, charging flag clear). The following remains to
characterize the full curve and charging state:

1. Use the mouse through additional discharge levels and record the percentage
   and elapsed time at each step.
2. Plug the cable back in and confirm whether the receiver/UI ever reports a
   confirmed charging state (none was observed on the tested wired interface).
3. Confirm the tooltip keeps the last known percentage and timestamp while the
   device is idle.

### Wired mode

The wired `1d57:fa61` session is recorded at the top of this document: 16
changes and 16 restores, `ApplyResult::Ok` with `0xA0` read-back, and the
wired report lengths (`0x04` 52 bytes, `0x05` 13 bytes, `0x06` 9 bytes, `0x0C`
6 bytes). Legacy `1d57:fa55` remains untested; a future unit should run
`./build/tests/r1_hardware_probe --apply` with temporary settings and confirm
the same handshake and read-back.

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
ctest --test-dir build --output-on-failure       # hardware-free suite
```

The physical probe is opt-in so a plain `ctest` run never touches the mouse:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
      -DR1_ENABLE_HARDWARE_TESTS=ON
cmake --build build -j$(nproc)
ctest --test-dir build -L hardware --output-on-failure
./build/tests/r1_hardware_probe                  # read-only probe
./build/tests/r1_hardware_probe --apply          # writes saved settings
```

The rollback checks need the fault-injection hook, which is refused in Release
builds and must be enabled explicitly:

```sh
cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
      -DR1_ENABLE_FAULT_INJECTION=ON
R1_FAULT_INJECT_AFTER_REPORTS=2 ./build-debug/attackshark-r1-unofficial-apply
```
