# CYD agent quick start

Follow the README first, especially **Recreate a configured two-device setup**.
The README contains the current default layout, supported behavior, commands,
and examples. Do not turn this runbook into a separate design specification.

## Ask only these questions

1. Use the **default setup**, or request changes?
2. **One CYD**, or one app-deck CYD plus a status-only peer?
3. **Which two applications** should buttons 1 and 2 launch or focus?
4. Use the default **smiley and heart** peer emojis, or different supported
   icons?
5. Use the default quiet hours, or provide start/end times and timezone?
6. Preview in **CYD-Emulator before flashing**?
7. On Windows, start the companion automatically at sign-in?

Do not ask detailed design questions unless the person requests customization.
Use the README screenshot and committed examples as the default UI. Keep all
MAC addresses, app commands, timezone, and schedule values in ignored local
files.

## Default path

1. Read `README.md` and preserve existing ignored `*.local.*` files.
2. Copy the documented example files only when their local destinations do
   not already exist.
3. If a preview is requested, use `cyd-emulator-preview` as documented in the
   README. Explain that BLE, PC app launch/focus, and ESP-NOW require hardware
   verification.
4. List serial devices and read each board's Wi-Fi MAC with `esptool read-mac`.
5. If no CYD appears, use a known data-capable cable and try the board's
   **Micro USB port instead of USB-C**, preferably directly on the PC. Some
   dual-USB CYDs power from one connector but expose their CH340 serial bridge
   more reliably on the other.
6. Build and flash:
   - `desk-device` for the app deck.
   - `status-device` for the optional peer.
7. Verify display, touch, buttons, status sync, emoji delivery, and quiet hours
   only where those features were requested.
8. Start the companion. Install the Windows sign-in shortcut only if approved.

Before every flash, re-read the connected board's MAC because identical CYDs
may reuse the same COM port. Do not erase the full flash or overwrite existing
local configuration without explicit approval.

## Done

Report the selected mode, any requested exceptions from the defaults, the
firmware targets flashed, and the physical checks performed. Point the person
back to the README for configuration and recovery commands.
