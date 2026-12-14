#!/usr/bin/env python3

import argparse
import ctypes
from ctypes import wintypes
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

@dataclass(frozen=True)
class AppProfile:
    label: str
    process_names: tuple[str, ...]
    title_pattern: str = ".+"
    shortcut: str | None = None
    command: tuple[str, ...] = ()
    uri: str | None = None
    app_id: str | None = None


def load_apps(path: Path) -> dict[str, AppProfile]:
    with path.open(encoding="utf-8") as source:
        values = json.load(source)
    if not isinstance(values, dict) or not values:
        raise ValueError("App profiles must be a non-empty JSON object")
    profiles = {}
    for key, value in values.items():
        if not isinstance(key, str) or not isinstance(value, dict):
            raise ValueError("Each app profile must have a string key and an object value")
        processes = value.get("process_names")
        command = value.get("command", [])
        if not isinstance(processes, list) or not processes or not all(
            isinstance(item, str) and item for item in processes
        ):
            raise ValueError(f"{key}: process_names must be a non-empty array of names")
        if not isinstance(command, list) or not all(
            isinstance(item, str) and item for item in command
        ):
            raise ValueError(f"{key}: command must be an argument array")
        for field in ("label", "title_pattern", "shortcut", "uri", "app_id"):
            if field in value and not isinstance(value[field], str):
                raise ValueError(f"{key}: {field} must be a string")
        profile = AppProfile(
            label=value.get("label", key),
            process_names=tuple(processes),
            title_pattern=value.get("title_pattern", ".+"),
            shortcut=value.get("shortcut"),
            command=tuple(command),
            uri=value.get("uri"),
            app_id=value.get("app_id"),
        )
        re.compile(profile.title_pattern)
        if not any((profile.shortcut, profile.command, profile.uri, profile.app_id)):
            raise ValueError(f"{key}: configure a shortcut, command, uri, or app_id")
        profiles[key] = profile
    return profiles


@dataclass(frozen=True)
class Window:
    handle: int
    process_name: str
    title: str
    visible: bool = True


def matches_app(window: Window, app: AppProfile) -> bool:
    return (
        window.process_name.casefold() in {name.casefold() for name in app.process_names}
        and re.fullmatch(app.title_pattern, window.title, flags=re.IGNORECASE) is not None
    )


class WindowsDesktop:
    def __init__(self) -> None:
        if sys.platform != "win32":
            raise RuntimeError("Windows app activation requires Windows")
        self.user32 = ctypes.WinDLL("user32", use_last_error=True)
        self.kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        self.enum_callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        self.user32.EnumWindows.argtypes = [self.enum_callback, wintypes.LPARAM]
        self.user32.GetWindowTextLengthW.argtypes = [wintypes.HWND]
        self.user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
        self.user32.GetWindow.argtypes = [wintypes.HWND, wintypes.UINT]
        self.user32.GetWindow.restype = wintypes.HWND
        self.user32.GetForegroundWindow.restype = wintypes.HWND
        self.user32.GetWindowThreadProcessId.argtypes = [
            wintypes.HWND, ctypes.POINTER(wintypes.DWORD)
        ]
        self.user32.GetWindowThreadProcessId.restype = wintypes.DWORD
        for name in ("IsWindowVisible", "IsIconic", "BringWindowToTop", "SetForegroundWindow"):
            getattr(self.user32, name).argtypes = [wintypes.HWND]
        self.user32.ShowWindowAsync.argtypes = [wintypes.HWND, ctypes.c_int]
        self.user32.AttachThreadInput.argtypes = [
            wintypes.DWORD, wintypes.DWORD, wintypes.BOOL
        ]
        self.user32.GetAsyncKeyState.argtypes = [ctypes.c_int]
        self.user32.GetAsyncKeyState.restype = ctypes.c_short
        self.user32.keybd_event.argtypes = [
            wintypes.BYTE, wintypes.BYTE, wintypes.DWORD, ctypes.c_size_t
        ]
        self.user32.keybd_event.restype = None
        self.kernel32.GetCurrentThreadId.restype = wintypes.DWORD
        self.kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        self.kernel32.OpenProcess.restype = wintypes.HANDLE
        self.kernel32.QueryFullProcessImageNameW.argtypes = [
            wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)
        ]
        self.kernel32.CloseHandle.argtypes = [wintypes.HANDLE]

    def process_name(self, window: int) -> str:
        process_id = wintypes.DWORD()
        self.user32.GetWindowThreadProcessId(window, ctypes.byref(process_id))
        process = self.kernel32.OpenProcess(0x1000, False, process_id.value)
        if not process:
            return ""
        try:
            path = ctypes.create_unicode_buffer(32768)
            size = wintypes.DWORD(len(path))
            if self.kernel32.QueryFullProcessImageNameW(process, 0, path, ctypes.byref(size)):
                return Path(path.value).name
            return ""
        finally:
            self.kernel32.CloseHandle(process)

    def find_window(self, app: AppProfile) -> Window | None:
        matches = []

        @self.enum_callback
        def visit(handle, _):
            length = self.user32.GetWindowTextLengthW(handle)
            if not length or self.user32.GetWindow(handle, 4):
                return True
            title = ctypes.create_unicode_buffer(length + 1)
            self.user32.GetWindowTextW(handle, title, len(title))
            window = Window(
                handle, self.process_name(handle), title.value,
                bool(self.user32.IsWindowVisible(handle)),
            )
            if matches_app(window, app):
                matches.append(window)
            return True

        if not self.user32.EnumWindows(visit, 0):
            raise ctypes.WinError(ctypes.get_last_error())
        return next((window for window in matches if window.visible), next(iter(matches), None))

    def focus(self, window: Window) -> None:
        if self.user32.IsIconic(window.handle) or not self.user32.IsWindowVisible(window.handle):
            self.user32.ShowWindowAsync(window.handle, 9)
        current_thread = self.kernel32.GetCurrentThreadId()
        for attempt in range(3):
            if attempt == 1 and not self.user32.GetAsyncKeyState(0x12) & 0x8000:
                # Windows releases its foreground lock when Alt is pressed.
                self.user32.keybd_event(0x12, 0, 0, 0)
                self.user32.keybd_event(0x12, 0, 2, 0)
            foreground = self.user32.GetForegroundWindow()
            foreground_thread = self.user32.GetWindowThreadProcessId(foreground, None)
            attached = False
            try:
                if foreground_thread and foreground_thread != current_thread:
                    attached = bool(
                        self.user32.AttachThreadInput(current_thread, foreground_thread, True)
                    )
                self.user32.BringWindowToTop(window.handle)
                self.user32.SetForegroundWindow(window.handle)
            finally:
                if attached:
                    self.user32.AttachThreadInput(current_thread, foreground_thread, False)
            time.sleep(0.1)
            if self.user32.GetForegroundWindow() == window.handle:
                return
        raise RuntimeError("Windows did not grant foreground focus to the app")

    def launch(self, app: AppProfile) -> None:
        if app.shortcut:
            for variable in ("APPDATA", "PROGRAMDATA"):
                programs = Path(os.environ[variable]) / "Microsoft" / "Windows" / "Start Menu" / "Programs"
                shortcut = next(programs.rglob(app.shortcut), None)
                if shortcut is not None:
                    os.startfile(str(shortcut))
                    return
        if app.command:
            subprocess.Popen(app.command, creationflags=subprocess.CREATE_NO_WINDOW)
        elif app.uri:
            os.startfile(app.uri)
        elif app.app_id:
            subprocess.Popen(["explorer.exe", f"shell:AppsFolder\\{app.app_id}"])
        else:
            raise FileNotFoundError(f"{app.label}: Start Menu shortcut was not found")


def activate_app(app: AppProfile, desktop: WindowsDesktop | None = None) -> str:
    desktop = desktop if desktop is not None else WindowsDesktop()
    window = desktop.find_window(app)
    result = "focused"
    if window is None:
        desktop.launch(app)
        result = "launched"
        deadline = time.monotonic() + 15
        while window is None and time.monotonic() < deadline:
            time.sleep(0.2)
            window = desktop.find_window(app)
        if window is None:
            raise TimeoutError(f"{app.label} did not show a window within 15 seconds")
    desktop.focus(window)
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description="Launch a Windows app or focus its existing window.")
    parser.add_argument("app", help="Profile key in the local app configuration")
    parser.add_argument(
        "--config", type=Path, default=Path(__file__).with_name("windows-apps.local.json")
    )
    args = parser.parse_args()
    try:
        apps = load_apps(args.config)
        if args.app not in apps:
            raise ValueError(f"Unknown app profile: {args.app}")
        app = apps[args.app]
        result = activate_app(app)
        print(f"{app.label}: {result}", flush=True)
    except Exception as error:
        print(f"{args.app}: {error}", file=sys.stderr, flush=True)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
