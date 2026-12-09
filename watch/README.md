# T-Watch Ultra — WatchOS foundation

Standalone firmware for the **LILYGO T-Watch Ultra** (ESP32-S3, 410 × 502 AMOLED).
This project lives alongside Dashboard's Android launcher and Windows companion;
it has its own toolchain, tests, and CI artifacts. It does not connect to either app.

## Build on Windows

Install Python 3.12 or newer, then run these commands from the repository root in PowerShell:

```powershell
python watch/scripts/watch.py setup
python watch/scripts/test.py
python watch/scripts/watch.py check-hardware
python watch/scripts/watch.py build
python watch/scripts/test_ui.py
```

The first setup downloads the pinned Arduino CLI, Arduino-ESP32 3.3.13, and vendor
libraries into `watch/.cache/`. It does not alter your global Arduino installation.
Allow several GB of disk space and time for the initial download and compilation.
Subsequent builds reuse the local cache. Internet access is needed for setup only.
The model tests bootstrap checksum-verified Zig 0.14.1 on Windows if no C++ compiler
is available. On Linux, install Python and `g++`; the same commands work.

Dependency revisions are in [dependencies.json](dependencies.json). The vendor
bundle supplies LVGL 9.6.0 and all transitive board-driver dependencies. Upgrade
the bundle and board library together, then rerun both smoke and firmware builds.

Outputs:

- `watch/build/WatchOS/`: firmware, bootloader, partition table, ELF, and merged image.
- `watch/build/HardwareCheck/`: independent display/touch smoke firmware.
- `watch/build/tests/`: portable test executable.
- `watch/build/ui-tests/`: headless LVGL tests and rendered PNGs of the actual UI.

## Flash and recover

Choose the RF variant matching your order. SX1262 is the build default; the radio
remains inactive. Other options are SX1280, CC1101, LR1121, and SI4432.

```powershell
python watch/scripts/watch.py ports
python watch/scripts/watch.py upload --port COM5 --radio SX1262
python watch/scripts/watch.py monitor --port COM5
```

`upload` compiles before uploading. Replace COM5 with the detected device port.
Flashing replaces the factory application. The tools do not erase all flash by
default, but changing partition layouts can affect prior data. The firmware uses
the vendor's 16 MB / 3 MB application partition layout.

If the watch sleeps before uploading, connect USB-C, hold **BOOT**, press and release
**RST**, then release BOOT. Run upload and press RST when it finishes. Reset and
bootloader entry are hardware functions; software mappings do not replace them.
To flash the smoke build, use the cached CLI and its own input directory:

```powershell
watch/.cache/cli/arduino-cli.exe --config-file watch/.cache/arduino-cli.yaml upload --fqbn esp32:esp32:twatch_ultra --port COM5 --input-dir watch/build/HardwareCheck watch/examples/HardwareCheck
```

The smoke firmware does not automatically sleep. Tap its button to verify touch
input before flashing WatchOS. Exit the serial monitor with Ctrl+C before uploading.

## Controls and screens

**Left/right** cycles through Watch, Alarms, and Settings, wrapping at the ends.
**Up** opens contextual details (clock controls from Watch/Settings; a new alarm
from Alarms). **Down** returns from details. Use the top header for page gestures
on screens containing scrollable controls. Lists and rollers own vertical gestures
within their bounds. Detail screens also have a visible back button.

| Screen | Initial capabilities |
| --- | --- |
| Watch | Hours/minutes only, optional AM/PM, black background |
| Alarms | Eight slots, edit/delete/enable, one-shot or selected weekdays |
| Settings | Manual clock, 12/24-hour format, brightness, timeout, button actions, screen order, device/battery information |

Tap a screen in **Screen order** to move it one position upward. The watch face
always opens after an ordinary wake, regardless of its configured position.

| Button | Tap default | Hold default |
| --- | --- | --- |
| POWER | Sleep | Watch face |
| BOOT | Next screen | Settings |

Mappings can select no action, sleep, watch face, next screen, alarms, or settings.
BOOT holds use an 800 ms threshold and act on release. POWER holds use the PMIC's
hardware long-press event. Holds do not also perform taps. Hold POWER for about
six seconds for hardware shutdown; that gesture cannot be remapped.

During an alarm, **POWER tap dismisses** and **BOOT tap snoozes five minutes**;
ordinary hold mappings are suppressed. Touch buttons offer the same two actions.
Alerts vibrate at intervals, stop after 60 seconds, and then sleep. Simultaneous
alarms share one alert. Snooze applies to all alarms in that alert, including
one-shot alarms already marked delivered.

## Clock and saved data

First boot opens clock setup when RTC time is invalid. Set a local date and time;
daylight-saving changes are manual. No compile-time timestamp or network service
overwrites the clock. Internally, local wall time is encoded as UTC to avoid host
timezone effects. Supported dates are 2020–2099; impossible calendar dates are rejected.
Alarm editing uses 24-hour time even when the watch face uses 12-hour time.

A one-shot alarm targets its next occurrence, today or tomorrow. Repeat alarms use
Sunday–Saturday selections. Clock edits cancel snoozes and reschedule enabled
alarms strictly after the new time; they do not play elapsed alarms. Normal wake
latency has a two-minute delivery window. Alarms missed by more than two minutes
after power loss are skipped. Full hardware shutdown cannot deliver alarms.

Settings and alarms are stored in one versioned, CRC-protected NVS blob. Committed
edits and alarm delivery/snooze events write storage; time ticks and ordinary wakes
do not. Corrupt or unknown-version blobs recover to defaults. Defaults are 12-hour
time, 25% brightness, a 10-second timeout, no alarms, and the mappings above.
Uncommitted editor changes are discarded by sleep or navigation. A storage failure
rejects UI edits; scheduling continues in RAM and retries storage every five seconds
while awake. A CRC-protected copy in retained RTC memory preserves the latest state
through deep sleep, so a storage fault does not keep the display/CPU awake indefinitely.
On a deep-sleep wake, this copy is restored before retrying NVS. It is never loaded
after a cold boot or hardware reset. Alarm state cannot be guaranteed across such a
reset while storage is failing.

## Power behavior

The watch enters **deep sleep**, not just a black screen, after 5/10/15/30 seconds
of inactivity or a mapped sleep action. Either user button wakes it. Touch and wrist
motion do not wake it. A wake press is consumed. A pending alarm adds a single ESP32
timer deadline; there is no periodic background wake to check the time.

The vendor sleep implementation suspends the display/touch, disables unused rails
and ADC monitoring, and configures safe GPIO states. It intentionally retains the
display rail where required by this board. RTC backup power is retained to prioritize
time retention. The two-second vendor sleep teardown is included in deadline
calculation, and deadlines within five seconds keep the CPU awake until delivery.

The UI updates the time only at minute boundaries and redraws changed content.
While awake, short bounded task delays service touch/buttons. CPU scaling is enabled
where supported, with a 160 MHz fallback. Wi-Fi, Bluetooth, LoRa, GNSS, NFC, motion
sensing, microphone, speaker, and SD are not started. Haptics are powered only for
an alert. Charging uses vendor board defaults.

**Battery life has not been measured on the physical watch.** The vendor lists
approximately 1.1 mA for deep sleep with RTC backup retained; actual firmware current,
wake latency, and runtime must be measured. See the acceptance checklist.

## Architecture and expansion

- `Model.h`: portable state, recurrence/deadlines, input recognition, navigation, and binary serialization.
- `Services.h`: narrow storage and hardware interfaces; UI tests use in-memory implementations.
- `Board.h`: ESP32/LILYGO initialization, NVS, clock, buttons, haptics, and deep sleep.
- `UI.h` / `UI.cpp`: LVGL screens and editors. Modules expose create/activate/deactivate/destroy hooks.
- `WatchOS.ino`: event loop, alarm lifecycle, inactivity, storage retry, and sleep coordination.

To add a compiled-in screen, add a stable `Screen` ID before `Count`, update the
default order, and register its builder/lifecycle hooks in `UI::modules_`. Navigation
uses the configured order rather than a switch over screens. Changing persisted
screen IDs/order length requires a schema migration or explicit version bump; do
not reuse existing IDs. Long-lived services belong outside screen objects so page
changes cannot stop alarms. Hardware is accessed through service interfaces rather
than directly by widgets. There is no downloadable-app system in this milestone.

## Validation

Run the model tests and real LVGL headless tests with the commands above. The latter
exercise editors, calendar validation, storage-failure rollback, screen reordering,
alarm overlays, and repeated navigation, and save PNG render evidence.
These tests do not emulate PMIC timing, physical touch, haptic strength, or sleep current.

Local verification on December 9, 2026 (Windows, SX1262 build target):

| Check | Result |
| --- | --- |
| Portable C++ behavior tests | Passed |
| Real LVGL UI tests and PNG rendering | Passed, including pointer swipes and 100 navigation cycles |
| Vendor display/touch smoke build | Passed; 980,482 bytes flash, 70,212 bytes static RAM |
| WatchOS firmware build | Passed; below 40% of the application flash partition and 25% of static RAM capacity |
| Python script compilation and Git whitespace checks | Passed |

The compiler emits warnings from the pinned vendor code about the GPIO interrupt
macro and USB serial debugging. Hardware behavior and runtime memory/current still
require the physical checks below.

The `Watch firmware` GitHub Actions workflow builds only this project and publishes
firmware and UI evidence artifacts. It does not publish Android/Windows releases.

### Physical acceptance checklist — pending

| Check | Procedure / expected result |
| --- | --- |
| Display and touch | Flash HardwareCheck; verify taps, then flash WatchOS |
| Clock | Set time/date; verify minute boundary, 12/24-hour mode, invalid-date rejection |
| Navigation | Verify both directions, wrap, details/back, scrolling, and reordered pages |
| Buttons | Test every mapping, tap vs hold, wake-press consumption, hardware shutdown/recovery |
| Persistence | Restart and sleep/wake; verify configuration, alarms, and RTC time |
| Alarms awake | Test weekdays, one-shot, simultaneous events, dismiss, snooze, and 60-second timeout |
| Alarms asleep | Set a near-future alarm; sleep; record actual ring time and wake latency |
| Sleep cycles | At least 50 cycles using both wake buttons; no stuck interrupts or immediate wake loops |
| Power | Disconnect USB, measure battery-side sleep current; compare with vendor reference and investigate excess |
| Long run | Record battery use over at least 24 hours with a documented wake/brightness/alarm pattern |

Record hardware revision, radio variant, firmware commit, instrument, and results
before claiming measured runtime or hardware acceptance.

## Sources and licensing

Project source follows the repository's **GPL-3.0-or-later** contribution license.
Third-party source is downloaded unmodified into the ignored cache, with its
original licenses and notices. LilyGoLib and LVGL are MIT-licensed; the bundle
contains additional libraries with their own licenses. Preserve their notices and
include the pinned sources/license files when redistributing firmware.

- [Official T-Watch Ultra documentation](https://wiki.lilygo.cc/products/t-watch-series/t-watch-ultra/)
- [Pinned LilyGoLib source](https://github.com/Xinyuan-LilyGO/LilyGoLib/tree/99938360c944eb69a2c75937187b5d80b7d27f9b)
- [Pinned third-party bundle](https://github.com/Xinyuan-LilyGO/LilyGoLib-ThirdParty/tree/7279435d6ff92204596a93bfb60b4170ea6b738d)
