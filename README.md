# CYD Stream Deck + Busy Monitor

A complete project for an **ESP32-2432S028R Cheap Yellow Display** (CYD):

- Four one-touch Stream Deck actions on the left half of the screen.
- Independent **PARTNER STATUS** and **MY STATUS** panels on the right half.
- Direct CYD-to-CYD status sync over ESP-NOW, with no router or cloud service.
- Bluetooth LE action notifications for a macOS companion.
- A browser simulator showing two paired CYDs.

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

This build targets the common 2.8-inch `ESP32-2432S028R` CYD with an ILI9341 display and XPT2046 touch controller. The two CYDs should use the same board revision.

The firmware already contains the common CYD pins:

| Display | GPIO | Touch | GPIO |
| --- | ---: | --- | ---: |
| SCK | 14 | SCK | 25 |
| MOSI | 13 | MOSI | 32 |
| MISO | 12 | MISO | 39 |
| CS | 15 | CS | 33 |
| DC | 2 | IRQ | 36 |
| Backlight | 21 | | |

## Pair and flash the CYDs

1. Install [PlatformIO](https://platformio.org/) and connect the first CYD by USB.
2. Build and upload:

   ```sh
   pio run -t upload
   pio device monitor
   ```

3. Copy the `CYD Wi-Fi MAC:` value from the serial monitor.
4. Repeat for the second CYD and record its MAC.
5. In [include/config.h](include/config.h), put **the other CYD's** six-byte MAC in `PEER_MAC`. Optionally give each board a unique `DEVICE_NAME`, such as `Alex Desk CYD` and `Sam Desk CYD`.
6. Flash each CYD with its matching configuration. Both must use the same `ESPNOW_CHANNEL`.

After pairing, the upper right panel is the other person's **PARTNER STATUS** and is read-only. The lower right panel is **MY STATUS**. Tapping **MY STATUS** toggles only the local person's status, then sends it to the other CYD for display as their **PARTNER STATUS**. Both values survive rebooting. The displays communicate directly and do not need to join Wi-Fi. Keep the boards on the same Wi-Fi channel and within normal ESP-NOW radio range.

If the display reads `SET PEER MAC`, the placeholder address is still configured.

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

This protocol is intentionally small so the computer companion, button labels, and actual commands can be changed independently of the firmware.

## Notes and security

- ESP-NOW is not encrypted and status is intentionally visible only as a simple busy flag; no names or work data are transmitted.
- BLE button IDs are unauthenticated. Use this on trusted home/work desk hardware, and do not map buttons to sensitive commands.
- Touch calibration varies slightly between CYD batches. If taps land in the wrong half, the LovyanGFX touch config in [src/main.cpp](src/main.cpp) is the place to add the panel's `x_min`, `x_max`, `y_min`, and `y_max` calibration values.
