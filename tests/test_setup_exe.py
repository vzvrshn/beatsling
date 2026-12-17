"""Contract tests for the one-file installer, runnable without a Windows host."""

import importlib.util
import re
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('setup_builder', ROOT / 'packaging/windows/build_setup.py')
setup = importlib.util.module_from_spec(spec)
spec.loader.exec_module(setup)
WINDOWS = ROOT / 'packaging/windows'


def procedure(script, name):
    match = re.search(rf'^Function {re.escape(name)}\s*\n(.*?)^FunctionEnd', script, re.M | re.S)
    if not match:
        raise AssertionError(f'No function named {name}')
    return match[1]


class SetupTests(unittest.TestCase):
    def test_setup_uses_only_standard_wizard_controls(self):
        core = (WINDOWS / 'BeatSling.nsi').read_text(encoding='utf-8-sig')
        self.assertIn('!include "ClassicUI.nsh"', core)
        ui = (WINDOWS / 'ClassicUI.nsh').read_text(encoding='utf-8-sig')
        self.assertRegex(ui, r'PageEx directory\s+DirText "\$\(directoryText\)"\s+PageCallbacks "" "" CheckDirectory\s+PageExEnd')
        self.assertIn('PageEx instfiles', ui)
        self.assertIn('AutoCloseWindow false', ui)
        self.assertIn('CompletedText "$(scan)"', ui)
        self.assertIn('UninstPage uninstConfirm', ui)
        self.assertNotRegex(core + ui, r'(?im)^\s*(nsDialogs::|Page custom|InstallColors|SetCtlColors|SetFont|CreateFont|ChangeUI)')

    def test_folder_flow_keeps_custom_warning_and_standard_default(self):
        core = (WINDOWS / 'BeatSling.nsi').read_text(encoding='utf-8-sig')
        self.assertIn(r'InstallDir "$COMMONFILES64\VST3"', core)
        check = procedure(core, 'CheckDirectory')
        self.assertIn('$(warning)', check)
        self.assertIn('Call CheckLocation', check)
        self.assertIn(r'"$COMMONFILES64\VST3"', check)
        self.assertIn(r'"$PROGRAMFILES64\VST3"', check)
        self.assertIn('Caption "${PRODUCT}"', core)

    def test_allowed_display_names(self):
        for value in ('BeatSling', 'BeatSling', 'Beat Sling 2'):
            self.assertEqual(value, setup.display_name(value))

    def test_display_name_cannot_inject_commands_or_exceed_the_heading(self):
        for value in ('', ' ', ' BeatSling', 'BeatSling ', 'A' * 24, 'A\\B', 'X$0', 'X"', 'X\n!error Y'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                setup.display_name(value)

    def test_cross_build_emits_windows_paths_and_preserves_unrelated_files(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            path = root / 'BeatSling.vst3/Contents/Resources/License $01.txt'
            path.parent.mkdir(parents=True)
            path.touch()
            (root / 'other.txt').touch()
            files, install, uninstall = setup.nsis_files(root)
            self.assertEqual(files, [path])
            self.assertIn(r'SetOutPath "$INSTDIR\BeatSling.vst3\Contents\Resources"', install)
            self.assertIn(r'Delete "$INSTDIR\BeatSling.vst3\Contents\Resources\License $$01.txt"', uninstall)
            self.assertNotIn('/r ', '\n'.join(uninstall).lower())
