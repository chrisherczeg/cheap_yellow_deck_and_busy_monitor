# CYD setup runbook for an agent

Use this file as the starting brief for an agent configuring one or more
ESP32-2432S028R Cheap Yellow Displays (CYDs) from this repository.

The repository supports configurable app buttons, peer status, emoji messages,
time synchronization, quiet hours, and both one-board and two-board setups.
Do not assume the current maintainer's personal apps, MAC addresses, timezone,
schedule, or Windows shortcut settings.

## 1. Discover what the person wants

Before changing code or flashing hardware, ask the person for the following.
Keep the questions compact, but do not silently choose behavior that changes the
device's purpose.

1. **System shape**
   - One stream-deck CYD only.
   - One app-deck CYD plus one peer status CYD.
   - Two app-deck CYDs that also exchange status and emojis.
   - Status-only display with no PC actions.
2. **Host computer**
   - Windows, macOS, or Linux.
   - Which applications should buttons open or focus.
   - The exact Start Menu name, application ID, executable, URI, or shortcut
     to use on Windows.
3. **Button configuration**
   - Number of app buttons and the desired label/action for each.
   - Button colors and optional two-line labels.
   - Whether unsupported app launch/focus behavior is acceptable on non-Windows
     hosts. The current configurable app helper is Windows-specific; macOS uses
     the generic companion action configuration.
4. **Peer features**
   - Busy/free status synchronization.
   - Emoji messages. The current firmware has a smiley and heart, and can be
     extended for other drawings. Ask for the exact emoji or icon set.
   - Full-width status-only peer, or app buttons on the peer too.
5. **Screen behavior**
   - Local timezone and daylight-saving rule.
   - Quiet-hours start/end, or no quiet hours.
   - Manual wake duration during quiet hours.
   - Whether received emojis should auto-dismiss; the current behavior is five
     seconds with tap-to-dismiss.
6. **Preview preference**
   - Ask whether the person wants to see the layout in CYD-Emulator before
     flashing. Encourage this for label, color, emoji, or orientation changes.
7. **Persistence**
   - Should the Windows companion start at sign-in?
   - Does the person want a browser-simulator preview as well?
   - Is this a temporary test setup or the intended persistent setup?

Summarize the choices and get confirmation before flashing. Treat app commands,
device peer addresses, quiet-hour settings, timezone, and device names as
machine-local configuration. Never publish them unless the person explicitly
asks and confirms they are non-sensitive.

## 2. Inspect the checkout before acting

Read:

- `README.md`
- `platformio.ini`
- `platformio.local.example.ini`
- `include/config.local.example.h`
- `windows-apps.example.json`
- `companion-actions.windows.example.json`

Then check the working tree and existing ignored local configuration:

```powershell
git status --short
git check-ignore platformio.local.ini
git check-ignore include\config.local.h
```

Preserve unrelated work. Do not overwrite or commit:

- `platformio.local.ini`
- `include/config.local.h`
- `*.local.json`
- `.pio\`
- `.venv\`

If local files already exist, read and merge with them. Ask before replacing
custom labels, app commands, MAC addresses, or schedules.

## 3. Prepare dependencies and local configuration

On Windows:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt platformio esptool
Copy-Item platformio.local.example.ini platformio.local.ini
Copy-Item include\config.local.example.h include\config.local.h
Copy-Item windows-apps.example.json windows-apps.local.json
Copy-Item companion-actions.windows.example.json companion-actions.windows.local.json
```

Only copy examples when the destination file does not already exist.

On macOS/Linux, use the appropriate `python3 -m venv`, activate it, and install
the same requirements. The Windows focus/launch helper requires Windows; generic
BLE actions remain available elsewhere.

Edit ignored configuration to match the confirmed choices:

- `include/config.local.h`: MAC placeholders, labels, colors, device profiles,
  timezone, and compile-time fallback schedule.
- `platformio.local.ini`: local environment aliases and any machine-specific
  PlatformIO overrides.
- `windows-apps.local.json`: Windows process matching and launch method.
- `companion-actions.windows.local.json`: BLE button IDs to app profile keys.

Never put a real peer address or personal application path into a tracked file.

## 4. Preview before flashing when requested

The browser simulator is the quickest rough preview:

```sh
npm test
npm start
```

For the actual firmware display and touch behavior, use CYD-Emulator. Explain
that it emulates display, touch, UART, and persistence but intentionally does
not emulate BLE or ESP-NOW, so app launching and peer delivery must be checked
on hardware.

Build the configured preview:

```powershell
.\.venv\Scripts\python.exe -m platformio run -e cyd-emulator-preview
powershell -ExecutionPolicy Bypass -File tools\run-cyd-emulator.ps1 `
  -Environment cyd-emulator-preview `
  -ElfPath .pio\build\cyd-emulator-preview\firmware.elf
```

On macOS/Linux:

```sh
CYDEMU_ENVIRONMENT=cyd-emulator-preview \
  tools/run-cyd-emulator.sh .pio/build/cyd-emulator-preview/firmware.elf
```

The preview target reads the `CYD_DEVICE_PROFILE_DESK` values from the ignored
`include/config.local.h`, so it shows configured labels and colors. It still
uses emulator-safe display/touch code. If a requested feature is not represented
in the emulator, show what can be represented and state the hardware-only
limitation.

After the view opens, ask the person to verify orientation, button placement,
labels, colors, text wrapping, and icon shape. Iterate in local configuration
until the person approves the layout.

## 5. Detect and identify each CYD

List serial devices:

```powershell
.\.venv\Scripts\python.exe -m platformio device list
```

Read the Wi-Fi MAC for every connected board:

```powershell
.\.venv\Scripts\python.exe -m esptool --chip esp32 --port COMx read-mac
```

Record the MAC and physical board role in the local-only setup notes. A board's
Wi-Fi MAC is used for ESP-NOW, not its Bluetooth address. Identical boards may
reuse the same COM number when the cable is moved, so verify the MAC immediately
before every flash.

### If the CYD is not detected

1. Confirm the board is powered and use a known **data-capable** cable, not a
   charge-only cable.
2. Try the board's **Micro USB port first** if it has both USB-C and Micro USB.
   The CH340 bridge may be easier to detect on one connector, even when the
   other connector powers the board.
3. Connect through a direct PC port, avoiding hubs and docks temporarily.
4. Ask the person to disconnect/reconnect only one board at a time.
5. Check Windows Device Manager and PlatformIO again. A missing CH340/USB-SERIAL
   driver, an error state, or no new COM port indicates a driver/cable/port
   issue rather than a firmware issue.
6. Ask the person to try another known data cable and, if available, the
   known-working Micro USB cable from the first CYD.
7. Do not repeatedly change firmware while the wrong identical board is on the
   port. Re-read `read-mac` before uploading.

Do not erase the full flash unless the person explicitly requests it or the
normal upload cannot recover the device. If asked to erase, state that no
factory image can be restored unless it was backed up first.

## 6. Build the correct firmware

Choose the role:

- Generic app deck: `cyd-app-deck`
- Local app-deck alias: `desk-device`
- Status-only peer: `cyd-status-only` or `status-device`
- Single/ILI9341 hardware target: `cyd-st7789` is not for it; use the relevant
  ILI9341 target after confirming the board controller.
- Emulator only: `cyd-emulator-preview`

Confirm the panel controller/revision. Dual-USB ESP32-2432S028R variants are
often ST7789, but connector count is a strong clue, not proof. Use the
confirmed working target and ask the person to verify a sample screen rather
than flashing repeatedly based only on appearance.

Build before uploading:

```powershell
.\.venv\Scripts\python.exe -m platformio run -e desk-device
.\.venv\Scripts\python.exe -m platformio run -e status-device
```

For a one-board stream deck, only build the app deck. For two boards, configure
each board with the other board's Wi-Fi MAC. Both must use the same
`ESPNOW_CHANNEL`.

## 7. Flash safely and verify

Before each upload:

1. Confirm the serial port and expected MAC.
2. Confirm the firmware environment and board role.
3. Keep only the intended board on the data cable if identification is
   ambiguous.
4. Upload and capture serial output.

```powershell
.\.venv\Scripts\python.exe -m esptool --chip esp32 --port COMx read-mac
.\.venv\Scripts\python.exe -m platformio run -e desk-device -t upload --upload-port COMx
```

Check for:

- Successful boot with no repeating reset or partition-size error.
- Correct MAC printed as `CYD Wi-Fi MAC:`.
- Upright, unmirrored, correctly colored display.
- Touch coordinates matching the visible controls.
- No old UI remaining under the new UI.
- For one-board mode: each app button focuses or launches the configured app.
- For two-board mode: `PEER ONLINE`, status updates in both directions, and
  automatic recovery after power-cycling one CYD.
- For emoji: each configured sender displays the expected icon on the peer and
  the display returns after the configured timeout.
- For quiet hours: time is synchronized, daylight-saving behavior is correct,
  first touch only wakes, subsequent touches work, and incoming messages do not
  illuminate a dark display.

## 8. Run the companion

Foreground test:

```powershell
.\.venv\Scripts\python.exe companion.py `
  --actions companion-actions.windows.local.json `
  --quiet-start 22:00 `
  --quiet-end 07:00 `
  --wake-seconds 120
```

If the person approved sign-in startup on Windows:

```powershell
.\tools\install-windows-companion.ps1 `
  -QuietStart 22:00 `
  -QuietEnd 07:00 `
  -WakeSeconds 120
```

Use actual confirmed times in the command. Do not install the startup shortcut
without approval. After starting the companion, verify one physical button at a
time rather than assuming BLE mapping is correct.

## 9. Tests and finish criteria

Run the smallest relevant checks, then the build:

```powershell
.\.venv\Scripts\python.exe -m unittest discover -s test -p "test_*.py"
.\.venv\Scripts\python.exe -m platformio run -e desk-device
.\.venv\Scripts\python.exe -m platformio run -e status-device
```

Native protocol/quiet-hour tests can be built as described in `README.md`.
Also run `git diff --check`.

Stop only when:

- The requested firmware targets build.
- The correct board MACs were flashed.
- The person has confirmed the layout and physical buttons.
- Peer behavior, emoji delivery, and quiet hours are verified when requested.
- Local personal files remain ignored.
- The companion is running if requested.
- Any remaining hardware or Windows-focus limitation is stated plainly.

## Agent handoff template

When finished, report:

- Requested configuration and the intended role of each CYD.
- Board targets and ELF paths.
- MAC/port pairings, without exposing them publicly if they are considered
  private.
- Which firmware was flashed to each physical board.
- Emulator preview result, if used.
- Physical verification results.
- Companion/startup status.
- Any unsupported emoji or app behavior left for implementation.

