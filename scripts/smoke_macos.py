"""Private preview test on Darwin. The real user's VST3 folders are not touched."""
import argparse
import os
import platform
import subprocess
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from scripts.package import ROOT, sha256, validate_tools


def smoke(archive, ui_test):
    if platform.system() != 'Darwin':
        raise RuntimeError('Native smoke test requires macOS')
    if sha256(archive) != archive.with_suffix('.zip.sha256').read_text().split()[0]:
        raise RuntimeError('Preview checksum mismatch')
    with zipfile.ZipFile(archive) as z:
        if z.testzip() is not None:
            raise RuntimeError('Archive CRC mismatch')
        for entry in z.infolist():
            name = PurePosixPath(entry.filename)
            if '..' in name.parts or not name.parts or name.parts[0] != archive.stem:
                raise RuntimeError('Unexpected archive entry')
        for action in ['Install.command', 'Uninstall.command', 'mac-common.sh']:
            if z.read(archive.stem + '/' + action) != (ROOT / 'packaging/macos' / action).read_bytes():
                raise RuntimeError('Archive action differs from local source')
    package = archive.with_suffix('')
    if package.exists() or package.is_symlink():
        raise RuntimeError('Unpack the preview in a fresh directory')
    subprocess.run(['/usr/bin/ditto', '-x', '-k', archive, archive.parent], check=True)

    target = {'arm64': 'macos-arm64', 'x86_64': 'macos-x64'}[platform.machine()]
    with tempfile.TemporaryDirectory(prefix='BeatSling preview ') as directory:
        home = Path(directory).resolve()
        env = {'HOME': str(home), 'PATH': '/usr/bin:/bin:/usr/sbin:/sbin',
               'TMPDIR': str(home) + '/', 'LC_ALL': 'en_US.UTF-8'}

        def run(*args, **changes):
            subprocess.run(args, check=True, env={**env, **changes}, cwd=home, timeout=100)

        audio = home / 'Documents/BeatSling/Beats/user.mp3'
        audio.parent.mkdir(parents=True)
        audio.write_bytes(b'preserve me')
        plugin = home / 'Library/Audio/Plug-Ins/VST3/BeatSling.vst3'
        tools = home / 'Library/Application Support/BeatSling/tools'
        run('/bin/bash', package / 'Install.command')
        validate_tools(tools, target)
        run('/usr/bin/codesign', '--verify', '--strict', plugin)
        run(tools / 'yt-dlp', '--ignore-config', '--no-plugin-dirs', '--version')
        run(tools / 'qjs', '-e', 'if (6*7 !== 42) throw Error("bad JS")')
        example = home / 'test beat.mp3'
        run(tools / 'ffmpeg', '-v', 'error', '-nostdin', '-f', 'lavfi', '-i', 'sine=frequency=440:duration=2',
            '-c:a', 'libmp3lame', '-q:a', '0', example)
        run(tools / 'ffmpeg', '-v', 'error', '-nostdin', '-protocol_whitelist', 'file,pipe',
            '-i', example, '-vn', '-ac', '1', '-ar', '22050', '-c:a', 'pcm_f32le', home / 'analysis.wav')
        run(ui_test.resolve(), BEATSLING_PREVIEW_TEST_FILE=str(example))
        run('/bin/bash', package / 'Uninstall.command')
        if plugin.exists() or tools.exists() or audio.read_bytes() != b'preserve me':
            raise RuntimeError('Uninstall removed the wrong files')
    print('Mac ZIP, isolated install, helpers, real MP3 preview and removal passed.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('archive', type=Path)
    parser.add_argument('--ui-test', required=True, type=Path)
    args = parser.parse_args()
    smoke(args.archive.resolve(), args.ui_test)
