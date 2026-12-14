import unittest
from pathlib import Path
from unittest.mock import Mock, call, mock_open, patch

from windows_actions import AppProfile, Window, WindowsDesktop, activate_app, load_apps, matches_app


class WindowsActionTests(unittest.TestCase):
    def setUp(self):
        self.editor = AppProfile("Editor", ("editor.exe",), command=("editor.exe",))
        self.tool = AppProfile(
            "Desktop Tool", ("pythonw.exe",), r"(?:\(\d+\)\s*)?Desktop Tool",
            shortcut="Desktop Tool.lnk",
        )

    def test_existing_hidden_window_is_focused_without_launching(self):
        window = Window(42, "pythonw.exe", "(3) Desktop Tool", visible=False)
        desktop = Mock()
        desktop.find_window.return_value = window

        self.assertEqual(activate_app(self.tool, desktop), "focused")
        desktop.focus.assert_called_once_with(window)
        desktop.launch.assert_not_called()

    @patch("windows_actions.time.sleep")
    def test_missing_app_is_launched_once_then_focused(self, _sleep):
        window = Window(42, "editor.exe", "Editor")
        desktop = Mock()
        desktop.find_window.side_effect = [None, None, window]

        self.assertEqual(activate_app(self.editor, desktop), "launched")
        desktop.launch.assert_called_once_with(self.editor)
        desktop.focus.assert_called_once_with(window)

    @patch("windows_actions.time.monotonic", side_effect=[0, 16])
    def test_launch_timeout_does_not_spawn_duplicate_instances(self, _clock):
        desktop = Mock()
        desktop.find_window.return_value = None

        with self.assertRaises(TimeoutError):
            activate_app(self.editor, desktop)
        desktop.launch.assert_called_once_with(self.editor)
        desktop.focus.assert_not_called()

    def test_focus_failure_does_not_launch_a_duplicate(self):
        desktop = Mock()
        desktop.focus.side_effect = RuntimeError("Focus denied")

        with self.assertRaisesRegex(RuntimeError, "Focus denied"):
            activate_app(self.editor, desktop)
        desktop.launch.assert_not_called()

    def test_title_matching_ignores_other_processes_and_secondary_windows(self):
        self.assertTrue(matches_app(Window(1, "PYTHONW.EXE", "(12) Desktop Tool"), self.tool))
        self.assertFalse(matches_app(Window(2, "pythonw.exe", "Secondary Window"), self.tool))
        self.assertFalse(matches_app(Window(3, "editor.exe", "Desktop Tool"), self.tool))

    def test_profile_loading_validates_launch_and_process_configuration(self):
        source = '{"editor":{"process_names":["editor.exe"],"command":["editor.exe"]}}'
        with patch.object(Path, "open", mock_open(read_data=source)):
            profile = load_apps(Path("apps.json"))["editor"]
        self.assertTrue(matches_app(Window(1, "EDITOR.EXE", "Document"), profile))
        for invalid in (
            '{"editor":{"process_names":"editor.exe","command":["editor.exe"]}}',
            '{"editor":{"process_names":["editor.exe"],"command":"editor.exe"}}',
            '{"editor":{"process_names":["editor.exe"]}}',
        ):
            with self.subTest(source=invalid), patch.object(Path, "open", mock_open(read_data=invalid)):
                with self.assertRaises(ValueError):
                    load_apps(Path("apps.json"))

    @patch("windows_actions.subprocess.CREATE_NO_WINDOW", 0x08000000, create=True)
    @patch("windows_actions.subprocess.Popen")
    def test_configured_command_is_launched_without_a_shell(self, spawn):
        desktop = WindowsDesktop.__new__(WindowsDesktop)
        desktop.launch(self.editor)
        spawn.assert_called_once_with(("editor.exe",), creationflags=0x08000000)

    def desktop_for_focus(self):
        desktop = WindowsDesktop.__new__(WindowsDesktop)
        desktop.user32 = Mock()
        desktop.kernel32 = Mock()
        desktop.kernel32.GetCurrentThreadId.return_value = 1
        desktop.user32.GetWindowThreadProcessId.return_value = 2
        desktop.user32.GetAsyncKeyState.return_value = 0
        desktop.user32.IsIconic.return_value = False
        desktop.user32.IsWindowVisible.return_value = True
        return desktop

    @patch("windows_actions.time.sleep")
    def test_minimized_window_is_restored_and_foreground_lock_is_released(self, _sleep):
        desktop = self.desktop_for_focus()
        desktop.user32.IsIconic.return_value = True
        desktop.user32.GetForegroundWindow.side_effect = [99, 99, 99, 42]

        desktop.focus(Window(42, "editor.exe", "Editor"))

        desktop.user32.ShowWindowAsync.assert_called_once_with(42, 9)
        self.assertEqual(
            desktop.user32.keybd_event.call_args_list,
            [call(0x12, 0, 0, 0), call(0x12, 0, 2, 0)],
        )

    @patch("windows_actions.time.sleep")
    def test_visible_window_keeps_its_size_and_needs_no_synthetic_input(self, _sleep):
        desktop = self.desktop_for_focus()
        desktop.user32.GetForegroundWindow.return_value = 42

        desktop.focus(Window(42, "editor.exe", "Editor"))

        desktop.user32.ShowWindowAsync.assert_not_called()
        desktop.user32.keybd_event.assert_not_called()

    @patch("windows_actions.time.sleep")
    def test_user_held_alt_is_not_released(self, _sleep):
        desktop = self.desktop_for_focus()
        desktop.user32.GetAsyncKeyState.return_value = 0x8000
        desktop.user32.GetForegroundWindow.side_effect = [99, 99, 99, 42]

        desktop.focus(Window(42, "editor.exe", "Editor"))

        desktop.user32.keybd_event.assert_not_called()


if __name__ == "__main__":
    unittest.main()
