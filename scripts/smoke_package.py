"""Exercise the actual ZIP in isolated app-data folders, never the user's profile."""
import argparse
import os
import subprocess
import tempfile
import zipfile
from pathlib import Path, PurePosixPath
from scripts.package import ROOT, sha256, validate_tools


def smoke(archive):
    build = (ROOT / 'build').resolve()
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='BeatSling-package-smoke-', dir=build) as temp:
        target = Path(temp).resolve()
        if not target.is_relative_to(build):
            raise RuntimeError('Smoke test target is outside the build folder')
        with zipfile.ZipFile(archive) as z:
            if z.testzip() is not None:
                raise RuntimeError('ZIP CRC verification failed')
            for entry in z.infolist():
                name = PurePosixPath(entry.filename)
                if name.is_absolute() or '..' in name.parts or not name.parts or name.parts[0] != Path(archive).stem:
                    raise RuntimeError('Unexpected archive path')
            z.extractall(target)
        package = target / Path(archive).stem
        env = os.environ.copy()
        env['APPDATA'] = str(target / 'roaming')
        env['LOCALAPPDATA'] = str(target / 'local')
        env.pop('PSModulePath', None)
        installed_tools = target / 'roaming/BeatSling/tools'
        installed_plugin = target / 'local/Programs/Common/VST3/BeatSling.vst3'
        for item in [installed_tools, installed_plugin]:
            if not item.resolve().is_relative_to(target):
                raise RuntimeError('Unsafe installer test target')
        def run(script):
            result = subprocess.run(['powershell.exe', '-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', str(package / script)], env=env, capture_output=True, timeout=60)
            if result.returncode:
                raise RuntimeError(result.stderr.decode(errors='replace'))
        run('install.ps1')
        validate_tools(installed_tools, 'windows-x64')
        binary = 'Contents/x86_64-win/BeatSling.vst3'
        if sha256(installed_plugin / binary) != sha256(package / 'BeatSling.vst3' / binary):
            raise RuntimeError('Installed VST3 differs from package')
        audio = target / 'Documents/BeatSling/Beats/user.mp3'
        audio.parent.mkdir(parents=True)
        audio.write_bytes(b'keep user audio')
        run('uninstall.ps1')
        if installed_tools.exists() or installed_plugin.exists() or audio.read_bytes() != b'keep user audio':
            raise RuntimeError('Uninstall damaged audio or left the application behind')
    print('Package CRC, runtime installation, hashes and clean uninstall passed')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('archive', type=Path)
    smoke(ap.parse_args().archive.resolve())
