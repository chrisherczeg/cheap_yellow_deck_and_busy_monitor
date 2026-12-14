# CYD Stream Deck + Busy Monitor

A complete project for an **ESP32-2432S028R Cheap Yellow Display** (CYD):

- Four one-touch Stream Deck actions on the left half of the screen.
- Independent **PARTNER STATUS** and **MY STATUS** panels on the right half.
- Direct CYD-to-CYD status sync over ESP-NOW, with no router or cloud service.
- Bluetooth LE action notifications for a macOS companion.
- Configurable Windows app launch/focus profiles, plus direct smiley/heart messages between CYDs.
- A browser simulator showing two paired CYDs.

## Agent-guided setup

Point a coding agent at [`AGENT_RUNBOOK.md`](AGENT_RUNBOOK.md). It guides the
agent through asking what kind of CYD setup you want, collecting app/peer/emoji
and quiet-hour choices, previewing the firmware in an emulator, handling
Micro-USB/USB-C detection problems, identifying each board by MAC, and
verifying the completed hardware setup.

## Browser simulator

The simulator needs no dependencies:

```sh
npm start
```

Open <http://localhost:4173>. Each CYD has an independent **MY STATUS** control and a read-only **PARTNER STATUS** display. Tapping **MY STATUS** on one CYD updates **PARTNER STATUS** on the other. Each action tile records the button ID (`1` through `4`) that the real CYD sends over Bluetooth.

Run its tests with:

```sh
npm test
```

## Run the compiled firmware in CYD-Emulator

The browser simulator is useful for the paired-device experience, while
[CYD-Emulator](https://github.com/Wontfallo/CYD-Emulator) boots the actual ESP32
machine code and emulates the ILI9341 display, XPT2046 touch controller, UART,
NVS, backlight, and button peripherals.

The generic app-deck layout can be previewed before touching hardware:

![Generic app-deck firmware running in CYD-Emulator](docs/images/generic-app-deck-emulator.png)

The upstream CYD-Emulator release currently distributes a Windows 64-bit QEMU
core. This project pins the native Linux/macOS port while its
[upstream pull request](https://github.com/Wontfallo/CYD-Emulator/pull/1) is
reviewed.

On macOS or Linux:

```sh
tools/run-cyd-emulator.sh
```

The first run builds PICSimLab's ESP32 QEMU fork and may take several minutes.
On macOS, install the build dependencies with:

```sh
brew install meson ninja pkgconf libgcrypt glib pixman
```

The script accepts an optional ELF path:

```sh
tools/run-cyd-emulator.sh .pio/build/cyd-emulator/firmware.elf
```

After the live display opens, exercise a status toggle and an action tile with:

```sh
tools/test-cyd-emulator.sh
```

On Windows, run:

```powershell
powershell -ExecutionPolicy Bypass -File tools\run-cyd-emulator.ps1
```

To preview labels and colors from local app-deck configuration, use:

```powershell
powershell -ExecutionPolicy Bypass -File tools\run-cyd-emulator.ps1 `
  -Environment cyd-emulator-preview `
  -ElfPath .pio\build\cyd-emulator-preview\firmware.elf
```

The Windows script:

1. Builds the `cyd-emulator` PlatformIO environment.
2. Downloads a pinned local copy of CYD-Emulator when needed.
3. Accepts `.pio\build\cyd-emulator\firmware.elf` as the build to identify.
4. Flashes the `bootloader.bin`, `partitions.bin`, and `firmware.bin` generated
   beside that ELF into an emulated ESP32.
5. Opens the interactive emulator display.

An ELF is not itself a flash image, so it cannot be loaded directly into the
virtual flash chip. Its sibling `.bin` files contain the real machine code
executed by QEMU; the ELF remains the request/debug artifact used by the script.

The emulator build deliberately omits BLE and ESP-NOW startup because CYD-Emulator
does not currently emulate Bluetooth or ESP-NOW. The display initialization,
LovyanGFX drawing, XPT2046 touch decoding, hit testing, debounce, status
transitions, and NVS persistence are still the real firmware implementation.

After the live view is running, a deterministic smoke test can toggle **MY
STATUS**, press an action tile, and capture serial output:

```powershell
powershell -ExecutionPolicy Bypass -File tools\test-cyd-emulator.ps1
```

The native port replaces the Windows DLL with a shared library and uses the same
PICSimLab ESP32 QEMU core. The underlying source workflow is:

```sh
cyd-emu/core/build.sh
cyd-emu/tools/build-qemu-posix.sh
cyd-emu/cydemu.sh flash .pio/build/cyd-emulator --board esp32-2432s028r
```

The emulator-specific firmware uses TFT_eSPI and bit-banged XPT2046 input because
that combination is end-to-end tested by CYD-Emulator. The production target
keeps LovyanGFX and the hardware SPI touch path.

## Hardware

The default `esp32dev` build targets the common 2.8-inch `ESP32-2432S028R` CYD with an ILI9341 display and XPT2046 touch controller. The `cyd-st7789` build supports the ST7789 variant, tested on an AITRIP dual-USB (USB-C + Micro USB) board, with its matching color order and touch calibration. The two CYDs should use the same board revision.

For the ST7789 variant, build and upload with:

```sh
pio run -e cyd-st7789 -t upload
```

Its ELF is generated at `.pio/build/cyd-st7789/firmware.elf`. Use one data-capable USB cable at a time. Both hardware builds use a larger application partition so the BLE-enabled firmware fits in the board's 4 MB flash.

The firmware already contains the common CYD pins:

| Display | GPIO | Touch | GPIO |
| --- | ---: | --- | ---: |
| SCK | 14 | SCK | 25 |
| MOSI | 13 | MOSI | 32 |
| MISO | 12 | MISO | 39 |
| CS | 15 | CS | 33 |
| DC | 2 | IRQ | 36 |
| Backlight | 21 | | |

## Recreate a configured two-device setup

The committed files contain no configured peer addresses or machine-specific
app mappings. Local configuration is intentionally ignored by Git.

On Windows, create the Python environment and copy the examples:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt platformio esptool
Copy-Item platformio.local.example.ini platformio.local.ini
Copy-Item include\config.local.example.h include\config.local.h
Copy-Item windows-apps.example.json windows-apps.local.json
Copy-Item companion-actions.windows.example.json companion-actions.windows.local.json
.\.venv\Scripts\python.exe -m platformio device list
```

Connect each board with a data-capable USB cable and record its Wi-Fi MAC:

```powershell
.\.venv\Scripts\python.exe -m esptool --chip esp32 --port COMx read-mac
```

Replace `COMx` with the detected port. Windows may reuse the same COM number
when swapping identical boards, so identify the board by MAC before flashing.
Use one USB cable per board.

In `include\config.local.h`, put the other board's Wi-Fi MAC in each profile's
`CYD_PEER_MAC`. Configure the app labels, optional second text lines, RGB565
colors, and fallback quiet-hour schedule there. An optional `CYD_DEVICE_NAME`
override changes the BLE name; pass the matching `--name` to the companion.
Set `CYD_TIMEZONE` to the appropriate POSIX TZ rule for both boards; the
generic example uses `UTC0`.

In `windows-apps.local.json`, configure executable names and, if needed, a
window-title regular expression to recognize each app. Each profile can launch
an argument-array `command`, a Start Menu `shortcut`, a `uri`, or an `app_id`.
`Get-StartApps` lists installed Windows app IDs. The examples use a text editor
and calculator; replace them with your own apps. Match the profile keys to
`companion-actions.windows.local.json`.

Build and flash the two example profiles, replacing the port placeholders:

```powershell
.\.venv\Scripts\python.exe -m platformio run -e desk-device -t upload --upload-port COMx
.\.venv\Scripts\python.exe -m platformio run -e status-device -t upload --upload-port COMy
```

The separate ELFs are `.pio\build\desk-device\firmware.elf` and
`.pio\build\status-device\firmware.elf`. The app-deck profile has two configured
app buttons and two emoji buttons. The status profile has two status panels
and an emoji button row, without PC app buttons.

If Windows cannot run PlatformIO's packaged esptool, enable the commented
`extra_scripts` section in `platformio.local.ini`. It selects the esptool
installed alongside the Python interpreter, without changing Windows security
settings. The firmware platform and hardware libraries are pinned to the
versions used for validation.

The ignored files are `platformio.local.ini`, `include\config.local.h`, and
`*.local.json`; `.pio`, `.venv`, and emulator artifacts are also ignored.
Publish only generic examples, never copies containing your device or app
configuration.

## Pair and flash the CYDs manually

1. Install [PlatformIO](https://platformio.org/) and connect the first CYD by USB.
2. Build and upload:

   ```sh
   pio run -t upload
   pio device monitor
   ```

3. Copy the `CYD Wi-Fi MAC:` value from the serial monitor.
4. Repeat for the second CYD and record its MAC.
5. In an ignored `include/config.local.h`, put **the other CYD's** six-byte MAC in `CYD_PEER_MAC`, or supply it through a local firmware environment's build flags. Select the matching device profile when building. An optional `CYD_DEVICE_NAME` macro gives each board a unique BLE name.
6. Flash each CYD with its matching configuration. Both must use the same `ESPNOW_CHANNEL`.

After pairing, the upper right panel is the other person's **PARTNER STATUS** and is read-only. The lower right panel is **MY STATUS**. Tapping **MY STATUS** toggles only the local person's status, then sends it to the other CYD for display as their **PARTNER STATUS**. Both values survive rebooting. The displays communicate directly and do not need to join Wi-Fi. Keep the boards on the same Wi-Fi channel and within normal ESP-NOW radio range.

If the display reads `SET PEER MAC`, the placeholder address is still configured.

## Status-only companion CYD

The `cyd-status-only` target is a separate ST7789 firmware with two large,
full-width panels: read-only **PARTNER STATUS** above touch-controlled **MY
STATUS**. A smiley/heart button row underneath sends emoji messages to the peer.
It has no PC app buttons and does not start Bluetooth.

```sh
pio run -e cyd-status-only -t upload
```

Its ELF is `.pio/build/cyd-status-only/firmware.elf`; the configurable app deck's
separate ELF is `.pio/build/cyd-app-deck/firmware.elf`. Both profiles default to
an unconfigured peer MAC. Supply addresses using ignored local configuration
as shown above.

Both boards send a status heartbeat every two seconds, allowing either to
rejoin after being powered off. The footer shows **PEER ONLINE** only after
receiving a valid packet from the configured partner, and **PEER OFFLINE**
after seven seconds without one. Repeated heartbeats do not rewrite flash
storage.

## Time synchronization and quiet hours

The generic default turns off backlights from **10 PM through 7 AM in the configured timezone**.
Choose your own schedule through the companion's command-line options and
the fallback values in your local firmware configuration.
The ESP32s remain awake: status synchronization and radio messages continue.
A first tap wakes only that display, without launching an app, changing status,
or sending an emoji. Further touches work normally and extend the wake period
to two minutes after the last touch. Incoming status changes and emojis never
wake a dark display; emojis received while dark are discarded rather than
shown later.

The PC companion sends UTC time and quiet-hour settings on connection and every
60 seconds. The app-button CYD relays its current time/settings to the status
CYD immediately and every 10 seconds, including while the PC is disconnected.
The `CYD_TIMEZONE` POSIX TZ rule runs on each ESP32, so configured daylight-saving
transitions work even if the PC is asleep. The default is UTC; configure the
same local timezone on both boards. No router connection or NTP server is needed.

After a full power loss, the backlight stays off until valid time arrives or
someone taps to wake it temporarily. The status CYD obtains time from its peer;
the original CYD needs the PC companion to establish time after losing power.
Each board keeps time while powered. Schedule changes are saved in NVS only
when the settings actually change; periodic time updates do not write flash.

The defaults can be changed when starting the PC companion:

```powershell
.\.venv\Scripts\python.exe companion.py --actions companion-actions.windows.local.json --quiet-start 22:00 --quiet-end 07:00 --wake-seconds 120
```

Times are interpreted in the firmware's timezone, regardless of the PC's timezone. Start is
inclusive and end is exclusive; matching start/end times disable scheduled
quiet hours. If using a sign-in shortcut, put custom options in its arguments.
The emulator deliberately stays in daytime mode for display/touch testing.

## Configurable app-deck profile

For the dual-USB ST7789 board, this firmware has two configurable app buttons,
a smiley button, and a heart button. Labels and colors come from your local
header rather than application-specific code:

```sh
pio run -e cyd-app-deck -t upload
```

Action tiles flash with a bright border and fade back over 280 ms. Each touch
fires once, even when held down; touching the partner panel or gaps does not
launch an app. This feedback confirms the touch, not that the PC action succeeded.

Run the Windows companion from PowerShell:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe companion.py --actions companion-actions.windows.local.json
```

The companion restores minimized or hidden app windows and brings existing
instances to the foreground before considering a launch. Window recognition and
launch commands come from `windows-apps.local.json`, not hardcoded app names.
Smiley/heart presses travel directly to the configured peer over ESP-NOW,
not BLE, and never launch a PC app. A received emoji fills the screen for five
seconds, then restores the current statuses; tapping dismisses it early without
activating the controls underneath. Status synchronization continues while the
emoji is visible, and the emoji itself is not saved across reboots. Both CYDs
need updated firmware to exchange emoji messages. Other firmware and companion
profiles retain their original labels and actions.

Windows commands run without flashing a console window. Relative command paths
are resolved from the project directory, and `python` uses the companion's own
interpreter. The companion must remain running for the buttons to control the PC;
these commands do not install a sign-in startup task.
For unattended use, add `--log-file PATH` to append connection and action results
to a log. The companion reconnects after Bluetooth interruptions or CYD resets.

To install a per-user sign-in shortcut without a console window:

```powershell
.\tools\install-windows-companion.ps1 -QuietStart 22:00 -QuietEnd 07:00 -WakeSeconds 120
```

This requires the local JSON files and `.venv` to exist. It installs the
shortcut but does not start a second companion process immediately. To remove
automatic startup, remove `CYD Desk Companion.lnk` from your Windows Startup
folder. These OS-local settings and runtime logs are not committed.

Run companion regression tests with:

```powershell
.\.venv\Scripts\python.exe -m unittest discover -s test -p "test_*.py"
```

The packet decoder also has a native C++ test. From a Visual Studio Developer
Command Prompt, after creating `.pio\tests`, run:

```bat
cl /nologo /std:c++17 /EHsc /W4 /WX /Iinclude /Fo".pio\tests\peer_protocol_test.obj" /Fe".pio\tests\peer_protocol_test.exe" test\peer_protocol_test.cpp
.pio\tests\peer_protocol_test.exe
cl /nologo /std:c++17 /EHsc /W4 /WX /Iinclude /Fo".pio\tests\quiet_hours_test.obj" /Fe".pio\tests\quiet_hours_test.exe" test\quiet_hours_test.cpp
.pio\tests\quiet_hours_test.exe
```

## Run the macOS action companion

The companion subscribes to the CYD's BLE notification characteristic and converts the stable button IDs into local commands.

```sh
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
python companion.py
```

macOS will prompt for Bluetooth access. If you changed `DEVICE_NAME`, use:

```sh
python companion.py --name "Alex Desk CYD"
```

The default [companion-actions.json](companion-actions.json) maps:

| Button ID | Default macOS action |
| ---: | --- |
| 1 | Open ChatGPT |
| 2 | Open Claude |
| 3 | Open Word, Notion, and Asana |
| 4 | Start interactive screenshot selection and copy the result |

Edit the JSON to use other applications or commands. Each action is an argument array, so commands are launched directly without a shell. For a different board name, point at a separate action file with `--actions PATH`.

Actions that control applications require the corresponding macOS permissions if you add AppleScript, keyboard automation, or Accessibility-based commands.

## BLE protocol

The CYD advertises `Desk CYD` (or the configured name) with:

- Service: `3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1000`
- Notify characteristic: `3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1001`
- Payload: one unsigned byte containing the button ID

Time synchronization uses a read/write characteristic at
`3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1002`. Its 16-byte little-endian payload is
`<IIHHHH`: magic `0x43594454`, UTC Unix seconds, quiet start minute, quiet end
minute, manual-wake seconds, and a zero reserved field. Minute values are
0-1439; wake duration is 1-3600 seconds. The same packet is relayed over ESP-NOW
only to the configured peer. Older firmware without this characteristic can
still receive app actions from the companion.

This protocol is intentionally small so the computer companion, button labels, and actual commands can be changed independently of the firmware.

## Notes and security

- ESP-NOW is not encrypted; it carries busy flags, emoji IDs, and clock/schedule data. No names or work data are transmitted.
- BLE button IDs and clock writes are unauthenticated. Use this on trusted home/work desk hardware, and do not map buttons to sensitive commands.
- Touch calibration varies slightly between CYD batches. If taps land in the wrong half, the LovyanGFX touch config in [src/main.cpp](src/main.cpp) is the place to add the panel's `x_min`, `x_max`, `y_min`, and `y_max` calibration values.
