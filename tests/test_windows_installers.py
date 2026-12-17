import os
import shutil
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.name == 'nt', 'Windows installer checks')
class InstallerTests(unittest.TestCase):
    def test_install_uninstall_keeps_user_audio(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            package = root / 'package'
            package.mkdir()
            for name in ['install.ps1', 'uninstall.ps1']:
                shutil.copy2(ROOT / 'packaging/windows' / name, package / name)
            binary = package / 'BeatSling.vst3/Contents/x86_64-win/BeatSling.vst3'
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b'fixture')
            tools = package / 'tools'
            tools.mkdir()
            for name in ['yt-dlp.exe', 'ffmpeg.exe', 'ffprobe.exe', 'deno.exe', 'qjs.exe', 'manifest.json']:
                (tools / name).write_bytes(b'fixture')
            env = os.environ.copy()
            env.pop('PSModulePath', None)
            env['APPDATA'] = str(root / 'roaming')
            env['LOCALAPPDATA'] = str(root / 'local')
            audio = root / 'roaming/BeatSling/Beats/user.mp3'
            audio.parent.mkdir(parents=True)
            audio.write_bytes(b'keep me')
            for target in [root / 'local/Programs/Common/VST3/BeatSling.vst3', root / 'roaming/BeatSling/tools']:
                self.assertTrue(target.resolve().is_relative_to(root))
            for script in ['install.ps1', 'uninstall.ps1']:
                result = subprocess.run(['powershell.exe', '-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', str(package / script)], env=env, capture_output=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))
            self.assertEqual(audio.read_bytes(), b'keep me')
            self.assertFalse((root / 'roaming/BeatSling/tools').exists())
            self.assertFalse((root / 'local/Programs/Common/VST3/BeatSling.vst3').exists())

    def test_zip_path_guard_accepts_valid_archive_and_rejects_escape(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            good, bad = root / 'good.zip', root / 'bad.zip'
            with zipfile.ZipFile(good, 'w') as archive:
                archive.writestr('folder/tool.exe', b'fixture')
            with zipfile.ZipFile(bad, 'w') as archive:
                archive.writestr('../outside.exe', b'escape')
            env = os.environ.copy()
            env.pop('PSModulePath', None)
            env['BEATSLING_FETCH_SCRIPT'] = str(ROOT / 'scripts/fetch-tools-windows.ps1')
            env['BEATSLING_ZIP_ROOT'] = str(root)
            code = r'''
$ErrorActionPreference='Stop'
$ast=[Management.Automation.Language.Parser]::ParseFile($env:BEATSLING_FETCH_SCRIPT,[ref]$null,[ref]$null)
$function=$ast.Find({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Expand-Checked'},$true)
Invoke-Expression $function.Extent.Text
Expand-Checked (Join-Path $env:BEATSLING_ZIP_ROOT 'good.zip') (Join-Path $env:BEATSLING_ZIP_ROOT 'output')
$rejected=$false
try { Expand-Checked (Join-Path $env:BEATSLING_ZIP_ROOT 'bad.zip') (Join-Path $env:BEATSLING_ZIP_ROOT 'bad-output') } catch { $rejected=$true }
if(-not $rejected){throw 'ZIP path escape was accepted'}
'''
            result = subprocess.run([shutil.which('pwsh') or 'powershell.exe', '-NoLogo', '-NoProfile', '-NonInteractive', '-Command', code], env=env, capture_output=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))
            self.assertFalse((root / 'outside.exe').exists())
