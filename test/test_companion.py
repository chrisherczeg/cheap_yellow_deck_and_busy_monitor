import subprocess
import asyncio
import argparse
import sys
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, Mock, patch

import companion


class CompanionTests(unittest.IsolatedAsyncioTestCase):
    def test_quiet_hours_parse_and_wire_packet_preserve_utc(self):
        settings = companion.TimeSettings(
            companion.parse_minute("22:00"), companion.parse_minute("07:00"), 120
        )
        packet = companion.build_time_packet(settings, 1797274800)
        self.assertEqual(len(packet), 16)
        self.assertEqual(
            companion.TIME_PACKET.unpack(packet), (companion.TIME_MAGIC, 1797274800, 1320, 420, 120, 0)
        )
        for value in ("24:00", "19:60", "night"):
            with self.subTest(value=value), self.assertRaises(argparse.ArgumentTypeError):
                companion.parse_minute(value)
        with self.assertRaises(ValueError):
            companion.build_time_packet(settings, 0)
        with self.assertRaises(ValueError):
            companion.build_time_packet(companion.TimeSettings(wake_seconds=0), 1797274800)

    @patch("builtins.print")
    @patch("companion.time.time", return_value=1797274800)
    async def test_time_sync_uses_acknowledged_ble_write(self, _clock, _print):
        client = Mock(write_gatt_char=AsyncMock())
        settings = companion.TimeSettings()

        await companion.sync_time(client, settings)

        client.write_gatt_char.assert_awaited_once_with(
            companion.TIME_UUID, companion.build_time_packet(settings, 1797274800), response=True
        )

    @patch("builtins.print")
    @patch("companion.asyncio.sleep", new_callable=AsyncMock)
    @patch("companion.BleakScanner.find_device_by_name", new_callable=AsyncMock)
    async def test_companion_retries_when_bluetooth_is_temporarily_unavailable(
        self, scan, _sleep, _print
    ):
        scan.side_effect = [RuntimeError("Bluetooth off"), asyncio.CancelledError()]

        with self.assertRaises(asyncio.CancelledError):
            await companion.connect("Desk CYD", {})

        self.assertEqual(scan.await_count, 2)

    @patch("companion.sys.platform", "win32")
    @patch("companion.subprocess.CREATE_NO_WINDOW", 0x08000000, create=True)
    @patch("companion.asyncio.create_subprocess_exec", new_callable=AsyncMock)
    async def test_windows_helper_uses_same_python_and_no_console(self, spawn):
        spawn.return_value = Mock(communicate=AsyncMock(return_value=(b"", None)), returncode=0)

        await companion.run_command(["python", "windows_actions.py", "editor"])

        spawn.assert_awaited_once_with(
            sys.executable, "windows_actions.py", "editor",
            cwd=Path(companion.__file__).parent,
            creationflags=subprocess.CREATE_NO_WINDOW,
            stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.STDOUT,
        )

    @patch("companion.sys.platform", "darwin")
    @patch("companion.asyncio.create_subprocess_exec", new_callable=AsyncMock)
    async def test_existing_macos_actions_keep_their_working_directory(self, spawn):
        spawn.return_value = Mock(wait=AsyncMock(return_value=0))

        await companion.run_command(["open", "-a", "ChatGPT"])

        spawn.assert_awaited_once_with("open", "-a", "ChatGPT")


if __name__ == "__main__":
    unittest.main()
