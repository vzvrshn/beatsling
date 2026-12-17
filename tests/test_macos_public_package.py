"""Portable ZIP and shell fixtures. These do not validate native macOS signing or Gatekeeper."""
import hashlib
import pathlib
import struct
import subprocess
import tempfile
import unittest
import zipfile

from scripts.package_public_macos import pack_release, inspect_source_kit, PIN, SIZE

ROOT = pathlib.Path(__file__).resolve().parents[1]
MOCK_BINARY = struct.pack('<II', 0xFEEDFACF, 0x0100000C) + bytes(256)
MOCK_FETCH = b'harmless downloaded fixture'
MOCK_PIN = hashlib.sha256(MOCK_FETCH).hexdigest()


class PublicMacInstallTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='BeatSling test ')
        self.addCleanup(tmp.cleanup)
        self.root = pathlib.Path(tmp.name)
        self.home = self.root / 'Home'
        self.home.mkdir()
        legacy = 'Beat' + 'Link'
        self.old = (
            self.home / 'Library/Audio/Plug-Ins/VST3' / (legacy + '.vst3/keep'),
            self.home / 'Library/Application Support' / (legacy + '/settings.txt'),
            self.home / 'Documents' / (legacy + '/Beats/keep.mp3'),
        )
        for path in self.old:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'old install stays')
        self.mock = self.root / 'commands'
        self.mock.mkdir()
        self.tmp = self.root / 'tmp'
        self.tmp.mkdir()
        self.calls = self.root / 'calls'
        self.asset = self.root / 'mock asset'
        self.asset.write_bytes(MOCK_FETCH)
        self.received = self.home / 'Library/Application Support/BeatSling'
        self.plugin_dest = self.home / 'Library/Audio/Plug-Ins/VST3/BeatSling.vst3'
        self.output = self.root / 'dist'
        self.plugin = self.root / 'BeatSling.vst3'
        (self.plugin / 'Contents/MacOS').mkdir(parents=True)
        (self.plugin / 'Contents/MacOS/BeatSling').write_bytes(MOCK_BINARY)
        (self.plugin / 'Contents/Info.plist').write_bytes(
            __import__('plistlib').dumps({'CFBundleExecutable':'BeatSling','CFBundleIdentifier':'audio.beatsling.plugin'}))
        self.runtime = self.root / 'tools'
        (self.runtime / 'licenses').mkdir(parents=True)
        for name in ('ffmpeg', 'qjs'):
            (self.runtime / name).write_bytes(MOCK_BINARY)
        for name in ('quickjs.txt', 'FFmpeg-COPYING.LGPLv2.1', 'lame.txt'):
            (self.runtime / 'licenses' / name).write_text('fixture license\n')
        (self.runtime / 'licenses/ffmpeg-build.txt').write_text('ffmpeg version 8.1.4 fixture\n')
        self.source = self.root / 'source-kit.zip'
        self.source.write_bytes(b'unverified fixture')
        self.command('uname', 'if [ "${1:-}" = -m ]; then echo arm64; else echo Darwin; fi')
        self.command('codesign', '[ ! -f "$TEST_FAIL_SIGNATURE" ] || exit 16')
        self.command('ditto', 'if [ -d "$1" ]; then cp -R "$1" "$2"; else cp -p "$1" "$2"; fi')
        self.command('curl', '''
printf 'download\n' >> "$TEST_CALLS"
while [ "$#" -gt 0 ]; do
  if [ "$1" = --output ]; then out="$2"; shift; fi
  shift
done
cp "$TEST_ASSET" "$out"
''')

    def command(self, name, commands):
        f = self.mock / name
        f.write_text('#!/bin/sh\nset -eu\n' + commands)
        f.chmod(0o755)
        return f

    def package(self):
        from unittest.mock import patch
        with patch('scripts.package_public_macos.inspect_source_kit'), patch(
            'scripts.package_public_macos.source_archive', return_value=b'app source'
        ):
            return pack_release(self.plugin, self.runtime, self.source, self.output)

    def prepare(self):
        archive = self.package()
        with zipfile.ZipFile(archive) as z:
            self.dest = self.root / z.namelist()[0].split('/')[0]
            z.extractall(self.root)
        inner = self.dest / 'Support/Install.command'
        code = inner.read_text().replace(PIN, MOCK_PIN).replace(str(SIZE), str(len(MOCK_FETCH)))
        for cmd in ('curl', 'codesign', 'ditto', 'uname'):
            code = code.replace('/usr/bin/'+cmd, cmd)
        inner.write_text(code)

    def run_installer(self, answer, uninstall=False, fail_signature=False):
        from os import environ
        cmd = ('Support/Uninstall.command' if uninstall else 'Install BeatSling.command')
        env = dict(environ, HOME=str(self.home), TMPDIR=str(self.tmp),
                   PATH=str(self.mock) + ':/usr/bin:/bin',
                   TEST_CALLS=str(self.calls), TEST_ASSET=str(self.asset),
                   TEST_FAIL_SIGNATURE=str(self.root / 'bad signature'))
        if fail_signature:
            (self.root / 'bad signature').touch()
        return subprocess.run(['bash', str(self.dest/cmd)], input=answer, text=True, env=env,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)

    def assert_old_preserved(self):
        for p in self.old:
            self.assertEqual(p.read_bytes(), b'old install stays')

    def test_release_zip_has_prompt_and_no_downloaded_binary(self):
        a = self.package()
        self.assertIn('BeatSling-0.1.1-Mac-Apple-Silicon.zip', a.name)
        with zipfile.ZipFile(a) as z:
            self.assertIsNone(z.testzip())
            names = z.namelist()
            self.assertFalse(any(n.endswith('/tools/yt-dlp') for n in names))
            root = names[0].split('/')[0]
            self.assertIn(root + '/Start Here.html', names)
            self.assertIn(root + '/Support/SHA256SUMS', names)
            self.assertIn(PIN, z.read(root + '/Support/Install.command').decode())
            self.assertIn('GitHub', z.read(root + '/Start Here.html').decode())

    def test_existing_downloader_in_input_is_refused(self):
        (self.runtime / 'yt-dlp').write_bytes(MOCK_FETCH)
        with self.assertRaisesRegex(ValueError, 'yt-dlp'):
            self.package()

    def test_path_contaminated_previous_native_ffmpeg_is_refused(self):
        (self.runtime / 'ffmpeg').write_bytes(MOCK_BINARY + b'/private/var/folders/dummy')
        with self.assertRaisesRegex(ValueError, 'Private build paths'):
            self.package()

    def test_bundled_payload_tampering_blocks_install_before_download(self):
        self.prepare()
        (self.dest / 'Support/tools/qjs').write_bytes(b'tampered')
        r = self.run_installer('y\n')
        self.assertNotEqual(r.returncode, 0, r.stdout)
        self.assertIn('The package has changed', r.stdout)
        self.assertFalse(self.calls.exists())
        self.assertFalse(self.received.exists())
        self.assertFalse(self.plugin_dest.exists())
        self.assert_old_preserved()

    def test_unverified_source_kit_is_refused(self):
        with self.assertRaisesRegex(ValueError, 'source kit'):
            inspect_source_kit(self.source)

    def test_decline_and_eof_never_access_network_or_change_state(self):
        self.prepare()
        for answer in ('n\n', '\n', ''):
            r = self.run_installer(answer)
            self.assertEqual(r.returncode, 0, r.stdout)
            self.assertIn('Nothing was installed', r.stdout)
            self.assertFalse(self.calls.exists())
            self.assertFalse(self.received.exists())
            self.assertFalse(self.plugin_dest.exists())
            self.assert_old_preserved()

    def test_incomplete_or_corrupt_download_refused_before_any_install_change(self):
        self.prepare()
        for body in (b'short', b'x' * len(MOCK_FETCH)):
            self.asset.write_bytes(body)
            r = self.run_installer('y\n')
            self.assertNotEqual(r.returncode, 0, r.stdout)
            self.assertIn('Nothing was installed', r.stdout)
            self.assertFalse(self.received.exists())
            self.assertFalse(self.plugin_dest.exists())
            self.assert_old_preserved()
            self.assertEqual(list(self.tmp.iterdir()), [])
        self.assertEqual(self.calls.read_text(), 'download\ndownload\n')

    def test_correct_hash_but_signature_failure_refused_before_install_changes(self):
        self.prepare()
        r = self.run_installer('y\n', fail_signature=True)
        self.assertNotEqual(r.returncode, 0, r.stdout)
        self.assertIn('signature', r.stdout)
        self.assertFalse(self.received.exists())
        self.assertFalse(self.plugin_dest.exists())
        self.assert_old_preserved()

    def test_opt_in_upgrade_decline_and_uninstall_preserve_unrelated_files(self):
        self.prepare()
        r = self.run_installer('yes\n')
        self.assertEqual(r.returncode, 0, r.stdout)
        downloaded = self.received / 'tools/yt-dlp'
        self.assertEqual(downloaded.read_bytes(), MOCK_FETCH)
        self.assertTrue(downloaded.stat().st_mode & 0o100)
        self.assertIn(MOCK_PIN, (self.received / 'installed.sha256').read_text())
        self.assertTrue(self.plugin_dest.exists())
        snapshot = {p.relative_to(self.received).as_posix():p.read_bytes() for p in self.received.rglob('*') if p.is_file()}
        r = self.run_installer('no\n')
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(snapshot, {p.relative_to(self.received).as_posix():p.read_bytes() for p in self.received.rglob('*') if p.is_file()})
        self.assertEqual(self.calls.read_text(), 'download\n')
        r = self.run_installer('y\n')
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(len(list(self.received.glob('Previous.*'))), 1)
        self.assertTrue(downloaded.exists())
        r = self.run_installer('', uninstall=True)
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertFalse(self.plugin_dest.exists())
        self.assertFalse(downloaded.exists())
        self.assert_old_preserved()
