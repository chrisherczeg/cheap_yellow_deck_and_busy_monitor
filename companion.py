#!/usr/bin/env python3

import argparse
import asyncio
import json
from pathlib import Path

from bleak import BleakClient, BleakScanner

SERVICE_UUID = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1000"
BUTTON_UUID = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1001"


async def run_command(command: list[str]) -> None:
    process = await asyncio.create_subprocess_exec(*command)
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


async def connect(name: str, actions: dict[str, list[list[str]]]) -> None:
    print(f"Looking for BLE device named {name!r}...")
    while True:
        device = await BleakScanner.find_device_by_name(name, timeout=8)
        if device is None:
            print("CYD not found; retrying...")
            continue

        print(f"Connecting to {device.address}...")
        try:
            async with BleakClient(device) as client:
                print("Connected. Deck buttons are ready.")

                def on_button(_characteristic, value: bytearray) -> None:
                    if not value:
                        print("Received an empty button notification")
                        return
                    asyncio.create_task(dispatch(value[0], actions))

                await client.start_notify(BUTTON_UUID, on_button)
                while client.is_connected:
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
    arguments = parser.parse_args()
    actions = load_actions(arguments.actions)
    await connect(arguments.name, actions)


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nStopped.")
