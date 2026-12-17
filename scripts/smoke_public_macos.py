"""Native validation of the polished Mac ZIP. Never uses the user's install folders."""
import argparse
import json
import os
import platform
import re
import stat
import subprocess
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from scripts.package import sha256
from scripts.package_public_macos import KIT_NAME, PIN, RELEASE, SIZE


def smoke(archive, ui_test, download, expected_manifest):
    if (platform.system(), platform.machine()) != ('Darwin', 'arm64'):
        raise RuntimeError('Native Apple Silicon macOS is required')
    assert sha256(archive) == archive.with_suffix('.zip.sha256').read_text().split()[0]
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
        seen = set()
        for row in z.infolist():
            p = PurePosixPath(row.filename)
            assert not p.is_absolute() and p.parts[0] == 'BeatSling - Mac' and '..' not in p.parts
            assert not stat.S_ISLNK(row.external_attr >> 16) and not p in seen
            assert not row.filename.endswith('/tools/yt-dlp')
            seen.add(p)

    with tempfile.TemporaryDirectory(prefix='BeatSling public QA ') as temp:
        base = Path(temp).resolve()
        home, extracted = base / 'Home', base / 'Extracted'
        home.mkdir()
        extracted.mkdir()
        tmp = base / 'tmp'
        tmp.mkdir()
        env = {'HOME': str(home), 'PATH': '/usr/bin:/bin:/usr/sbin:/sbin', 'TMPDIR': str(tmp)}

        def run(*cmd, answer=None, **extra_env):
            return subprocess.run(cmd, check=True, env={**env, **extra_env}, cwd=home, input=answer,
                                  text=True, timeout=240, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT).stdout

        run('/usr/bin/ditto', '-x', '-k', archive, extracted)
        package = extracted / 'BeatSling - Mac'
        installer = package / 'Install BeatSling.command'
        plugin = home / 'Library/Audio/Plug-Ins/VST3/BeatSling.vst3'
        support = home / 'Library/Application Support/BeatSling'
        tools = support / 'tools'
        legacy = 'Beat' + 'Link'
        untouched = [
            plugin.parent / f'{legacy}.vst3' / 'sentinel',
            support.parent / legacy / 'settings.txt',
            home / f'Documents/{legacy}/Beats/legacy.mp3',
            home / 'Documents/BeatSling/Beats/current.mp3',
        ]
        for item in untouched:
            item.parent.mkdir(parents=True, exist_ok=True)
            item.write_bytes(b'preserve me')

        assert 'Nothing was installed' in run('/bin/bash', installer, answer='n\n')
        assert not plugin.exists() and not support.exists()
        assert 'Nothing was installed' in run('/bin/bash', installer, answer='')
        assert not plugin.exists() and not support.exists()
        if not download:
            assert all(item.read_bytes() == b'preserve me' for item in untouched)
            print('Native ZIP extraction and installer decline / EOF passed; network was not requested.')
            return

        print(run('/bin/bash', installer, answer='y\n').strip())
        helper = tools / 'yt-dlp'
        assert helper.stat().st_size == SIZE and sha256(helper) == PIN
        run('/usr/bin/codesign', '--verify', '--strict', helper)
        run('/usr/bin/codesign', '--verify', '--strict', plugin)
        run('/usr/bin/xcrun', 'lipo', helper, '-verify_arch', 'arm64')
        assert run(helper, '--ignore-config', '--no-plugin-dirs', '--version').strip() == RELEASE
        files = json.loads((tools / 'manifest.json').read_text())['files']
        for entry in files:
            assert sha256(tools / entry['file']) == entry['sha256']
        assert sorted(f.relative_to(tools).as_posix() for f in tools.rglob('*') if f.is_file()) == sorted(
            ['manifest.json'] + [r['file'] for r in files])
        receipt = (support / 'installed.sha256').read_text()
        assert re.search(rf'^{PIN}  tools/yt-dlp$', receipt, re.M)

        def read_manifest(path):
            # JUCE's VST3 SDK writes trailing commas; this metadata is trusted build output.
            return json.loads(re.sub(r',(?=\s*[}\]])', '', path.read_text()))

        def classes(manifest):
            doc = read_manifest(manifest)
            return {(c['CID'], c['Category'], c['Name']) for c in doc['Classes']}

        manifest = plugin / 'Contents/Resources/moduleinfo.json'
        if expected_manifest:
            assert classes(manifest) == classes(expected_manifest), 'Mac / Windows VST3 identity differs'
        manifest_doc = read_manifest(manifest)
        exposed = [c['Name'] for c in manifest_doc['Classes'] if c['Category'] == 'Audio Module Class']
        assert exposed == ['BeatSling'], exposed

        run(tools / 'qjs', '-e', 'if (6*7 !== 42) throw Error("bad JS")')
        with zipfile.ZipFile(package / 'Support' / KIT_NAME) as kit:
            (base / 'source.m4a').write_bytes(kit.read('fixtures/aac-tone.m4a'))
        run(tools / 'ffmpeg', '-v', 'error', '-nostdin', '-protocol_whitelist', 'file,pipe',
            '-i', base / 'source.m4a', '-c:a', 'libmp3lame', '-q:a', '0', base / 'tone.mp3')
        run(tools / 'ffmpeg', '-v', 'error', '-nostdin', '-protocol_whitelist', 'file,pipe',
            '-i', base / 'tone.mp3', '-vn', '-ac', '1', '-ar', '22050', '-c:a', 'pcm_f32le', base / 'analysis.wav')
        run(ui_test.resolve(), BEATSLING_PREVIEW_TEST_FILE=str(base / 'tone.mp3'))
        assert 'Nothing was installed' in run('/bin/bash', installer, answer='no\n')
        assert sha256(helper) == PIN
        run('/bin/bash', package / 'Support/Uninstall.command')
        assert not plugin.exists() and not tools.exists()
        assert all(item.read_bytes() == b'preserve me' for item in untouched)
    print('Native ZIP install, exact upstream downloader and signature, FFmpeg/QuickJS, MP3 preview and removal passed.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--ui-test', required=True, type=Path)
    parser.add_argument('--yes-download-official-helper', action='store_true',
                        help='Explicitly authorizes the installer opt-in from this isolated native test')
    parser.add_argument('--windows-moduleinfo', type=Path,
                        help='Compare native Mac class IDs to the exact Windows release candidate')
    args = parser.parse_args()
    smoke(args.archive.resolve(), args.ui_test, args.yes_download_official_helper, args.windows_moduleinfo)
