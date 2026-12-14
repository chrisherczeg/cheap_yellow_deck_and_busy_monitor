#!/usr/bin/env python3

import argparse
import asyncio
from contextlib import ExitStack, redirect_stderr, redirect_stdout
from dataclasses import dataclass
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import time

from bleak import BleakClient, BleakScanner

SERVICE_UUID = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1000"
BUTTON_UUID = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1001"
TIME_UUID = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1002"
TIME_PACKET = struct.Struct("<IIHHHH")
TIME_MAGIC = 0x43594454
TIME_SYNC_SECONDS = 60


@dataclass(frozen=True)
class TimeSettings:
    quiet_start: int = 22 * 60
    quiet_end: int = 7 * 60
    wake_seconds: int = 120


def parse_minute(value: str) -> int:
    match = re.fullmatch(r"(\d{1,2}):(\d{2})", value)
    if match is None or int(match[1]) > 23 or int(match[2]) > 59:
        raise argparse.ArgumentTypeError("Use a local time in HH:MM format")
    return int(match[1]) * 60 + int(match[2])


def parse_wake_seconds(value: str) -> int:
    seconds = int(value)
    if not 1 <= seconds <= 3600:
        raise argparse.ArgumentTypeError("Wake duration must be between 1 and 3600 seconds")
    return seconds


def build_time_packet(settings: TimeSettings, unix_seconds: int | None = None) -> bytes:
    epoch = int(time.time()) if unix_seconds is None else unix_seconds
    if not 1704067200 <= epoch <= 4102444800:
        raise ValueError("PC clock must be between 2024 and 2100")
    if not (
        0 <= settings.quiet_start < 1440
        and 0 <= settings.quiet_end < 1440
        and 1 <= settings.wake_seconds <= 3600
    ):
        raise ValueError("Invalid quiet-hours settings")
    return TIME_PACKET.pack(
        TIME_MAGIC, epoch, settings.quiet_start, settings.quiet_end, settings.wake_seconds, 0
    )


async def sync_time(client: BleakClient, settings: TimeSettings) -> None:
    await client.write_gatt_char(TIME_UUID, build_time_packet(settings), response=True)
    print("Time and quiet-hours settings synchronized.")


async def run_command(command: list[str]) -> None:
    executable = sys.executable if command[0] == "python" else command[0]
    options = {}
    if sys.platform == "win32":
        options["cwd"] = Path(__file__).parent
        options["creationflags"] = subprocess.CREATE_NO_WINDOW
        options["stdout"] = asyncio.subprocess.PIPE
        options["stderr"] = asyncio.subprocess.STDOUT
    process = await asyncio.create_subprocess_exec(executable, *command[1:], **options)
    if sys.platform == "win32":
        output, _ = await process.communicate()
        if output:
            print(output.decode("utf-8", errors="replace").rstrip())
        result = process.returncode
    else:
        result = await process.wait()
    if result:
        print(f"Command failed ({result}): {' '.join(command)}")


async def dispatch(button_id: int, actions: dict[str, list[list[str]]]) -> None:
    commands = actions.get(str(button_id))
    if commands is None:
        print(f"No action configured for button {button_id}")
        return

    print(f"Button {button_id}: running {len(commands)} command(s)")
    for command in commands:
        await run_command(command)


def load_actions(path: Path) -> dict[str, list[list[str]]]:
    with path.open(encoding="utf-8") as action_file:
        actions = json.load(action_file)
    if not isinstance(actions, dict):
        raise ValueError("Action config must be a JSON object keyed by button ID")
    return actions


async def connect(
    name: str, actions: dict[str, list[list[str]]], time_settings: TimeSettings | None = None
) -> None:
    dispatch_lock = asyncio.Lock()

    async def handle_button(button_id: int) -> None:
        async with dispatch_lock:
            try:
                await dispatch(button_id, actions)
            except Exception as error:
                print(f"Button {button_id} failed: {error}")

    print(f"Looking for BLE device named {name!r}...")
    while True:
        try:
            device = await BleakScanner.find_device_by_name(name, timeout=8)
            if device is None:
                print("CYD not found; retrying...")
                continue

            print(f"Connecting to {device.address}...")
            options = {"winrt": {"use_cached_services": False}} if sys.platform == "win32" else {}
            async with BleakClient(device, **options) as client:
                print("Connected. Deck buttons are ready.")

                def on_button(_characteristic, value: bytearray) -> None:
                    if not value:
                        print("Received an empty button notification")
                        return
                    asyncio.create_task(handle_button(value[0]))

                await client.start_notify(BUTTON_UUID, on_button)
                clock = client.services.get_characteristic(TIME_UUID) if time_settings else None
                if time_settings and clock is None:
                    print("Firmware has no time-sync characteristic; app buttons remain available.")
                next_sync = 0.0
                while client.is_connected:
                    if clock is not None and time.monotonic() >= next_sync:
                        await sync_time(client, time_settings)
                        next_sync = time.monotonic() + TIME_SYNC_SECONDS
                    await asyncio.sleep(1)
        except Exception as error:
            print(f"BLE connection error: {error}")

        print("Disconnected; reconnecting...")
        await asyncio.sleep(1)


async def main() -> None:
    parser = argparse.ArgumentParser(description="Run computer actions from a CYD stream deck.")
    parser.add_argument("--name", default="Desk CYD", help="BLE device name set in include/config.h")
    parser.add_argument(
        "--actions",
        type=Path,
        default=Path(__file__).with_name("companion-actions.json"),
        help="Path to the button action JSON file",
    )
    parser.add_argument("--log-file", type=Path, help="Append companion output to this file")
    parser.add_argument(
        "--quiet-start", type=parse_minute, default="22:00",
        help="Quiet-hours start in the firmware's timezone (HH:MM)",
    )
    parser.add_argument(
        "--quiet-end", type=parse_minute, default="07:00",
        help="Quiet-hours end in the firmware's timezone (HH:MM)",
    )
    parser.add_argument(
        "--wake-seconds", type=parse_wake_seconds, default=120,
        help="Manual wake duration during quiet hours (default: 120)",
    )
    arguments = parser.parse_args()
    with ExitStack() as stack:
        if arguments.log_file:
            output = stack.enter_context(arguments.log_file.open("a", encoding="utf-8", buffering=1))
            stack.enter_context(redirect_stdout(output))
            stack.enter_context(redirect_stderr(output))
        actions = load_actions(arguments.actions)
        settings = TimeSettings(arguments.quiet_start, arguments.quiet_end, arguments.wake_seconds)
        await connect(arguments.name, actions, settings)


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nStopped.")
