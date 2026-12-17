"""Portable ZIP and filesystem tests. Fixtures are NOT a Mach-O or Gatekeeper test."""
import hashlib
import os
import plistlib
import shutil
import stat
import struct
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

from scripts.fetch_tools import audit_ffmpeg, build_quickjs
from scripts.package import build_package, matches_architecture, validate_tools
from scripts.write_manifest import write_manifest


ARM, INTEL = 0x0100000C, 0x01000007


def macho(cpu):
    return struct.pack('<II', 0xFEEDFACF, cpu) + bytes(256)


class MacPackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='BeatSling ')
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.tools = self.root / 'tools'
        (self.tools / 'licenses').mkdir(parents=True)
        for name in ['yt-dlp', 'ffmpeg', 'qjs', 'lib/libmp3lame.dylib']:
            path = self.tools / name
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(macho(ARM))
        for name in ['yt-dlp.txt', 'yt-dlp-third-party.txt', 'quickjs.txt',
                     'ffmpeg-build.txt', 'FFmpeg-LICENSE.txt']:
            (self.tools / 'licenses' / name).write_bytes(b'notice')
        write_manifest(self.tools, 'macos-arm64', {})
        self.plugin = self.root / 'BeatSling.vst3'
        self.binary = self.plugin / 'Contents/MacOS/BeatSling'
        self.binary.parent.mkdir(parents=True)
        self.binary.write_bytes(macho(ARM))
        self.info = self.plugin / 'Contents/Info.plist'
        self.info.write_bytes(plistlib.dumps({'CFBundleExecutable': 'BeatSling',
                                              'CFBundleIdentifier': 'audio.beatsling.plugin'}))

    def package(self):
        with patch('scripts.package.source_archive', return_value=b'fixture'):
            return build_package(self.plugin, self.tools, 'macos-arm64', self.root / 'dist')

    def test_universal_and_thin_binaries(self):
        self.assertFalse(matches_architecture(self.binary, 'macos-x64'))
        self.binary.write_bytes(struct.pack('>II', 0xCAFEBABE, 2)
                                + b''.join(struct.pack('>IIIII', cpu, 0, 0, 0, 0) for cpu in [ARM, INTEL]))
        self.assertTrue(matches_architecture(self.binary, 'macos-x64'))
        self.assertTrue(matches_architecture(self.binary, 'macos-arm64'))

    def test_loader_paths_do_not_depend_on_build_mac(self):
        for path in ('/opt/homebrew/opt/lame/lib/libmp3lame.dylib', '/usr/local/Cellar/lib.dylib',
                     '@rpath/libmp3lame.dylib', '@executable_path/lib/missing.dylib'):
            with self.subTest(path=path), patch('subprocess.check_output', return_value=(
                    f'ffmpeg:\n  {path} (compatibility version 1.0.0, current version 1.0.0)\n')):
                with self.assertRaises(RuntimeError):
                    audit_ffmpeg(self.tools / 'ffmpeg', self.tools)
        with patch('subprocess.check_output', return_value=(
                'ffmpeg:\n  /usr/lib/libSystem.B.dylib\n  @executable_path/lib/libmp3lame.dylib\n')):
            audit_ffmpeg(self.tools / 'ffmpeg', self.tools)

    def test_untrusted_quickjs_archive_stops_before_build(self):
        with patch('subprocess.run') as run:
            with self.assertRaisesRegex(RuntimeError, 'pin'):
                build_quickjs(self.binary, self.tools, 'arm64')
            run.assert_not_called()

    def test_wrong_dylib_architecture(self):
        (self.tools / 'lib/libmp3lame.dylib').write_bytes(macho(INTEL))
        with self.assertRaisesRegex(ValueError, 'architecture'):
            write_manifest(self.tools, 'macos-arm64', {})

    def test_missing_info(self):
        self.info.unlink()
        with self.assertRaisesRegex(ValueError, 'Info.plist'):
            self.package()

    def test_wrong_bundle_identity(self):
        self.info.write_bytes(plistlib.dumps({'CFBundleExecutable': 'BeatSling',
                                              'CFBundleIdentifier': 'other.vendor.app'}))
        with self.assertRaisesRegex(ValueError, 'Info.plist'):
            self.package()

    @unittest.skipIf(os.name == 'nt', 'symlink permissions depend on Windows settings')
    def test_symlink_to_payload_refused(self):
        (self.plugin / 'Contents/Resources').symlink_to(self.tools, target_is_directory=True)
        with self.assertRaisesRegex(ValueError, 'link'):
            self.package()

    def test_no_deno_fallback(self):
        (self.tools / 'qjs').rename(self.tools / 'deno')
        with self.assertRaisesRegex(ValueError, 'qjs'):
            write_manifest(self.tools, 'macos-arm64', {})

    def test_zip_contains_executable_tools_and_checksums(self):
        archive = self.package()
        with zipfile.ZipFile(archive) as z:
            for name in ['Install.command', 'Uninstall.command', 'tools/qjs', 'tools/yt-dlp',
                         'tools/ffmpeg', 'tools/lib/libmp3lame.dylib', 'BeatSling.vst3/Contents/MacOS/BeatSling']:
                info = z.getinfo(archive.stem + '/' + name)
                self.assertEqual(info.create_system, 3)
                self.assertTrue(info.external_attr >> 16 & stat.S_IXUSR, name)
            sums = z.read(archive.stem + '/SHA256SUMS').decode().splitlines()
            for row in sums:
                digest, name = row.split('  ', 1)
                self.assertEqual(hashlib.sha256(z.read(archive.stem + '/' + name)).hexdigest(), digest)
            self.assertEqual(len(sums), len([x for x in z.namelist()
                                               if x.startswith((archive.stem + '/tools/', archive.stem + '/BeatSling.vst3/'))]))

    @unittest.skipUnless(os.name == 'posix' and shutil.which('shasum'), 'requires POSIX shell and shasum')
    def test_install_update_reject_corruption_and_remove_preserves_audio(self):
        # Shell fixture for filesystem logic, not the native smoke test.
        home = self.root / 'Home с пробелами'
        home.mkdir()
        bin_dir = self.root / 'bin'
        bin_dir.mkdir()
        for name, script in {
            'uname': 'if [ "$1" = -m ]; then echo arm64; else echo Darwin; fi',
            'codesign': 'exit 0',
            'ditto': 'cp -R "$1" "$2"',
        }.items():
            f = bin_dir / name
            f.write_text('#!/bin/sh\n' + script + '\n')
            f.chmod(0o755)
        archive = self.package()
        with zipfile.ZipFile(archive) as z:
            z.extractall(self.root)
        package = self.root / archive.stem
        env = dict(os.environ, HOME=str(home), PATH=str(bin_dir) + ':' + os.environ['PATH'])
        plugin = home / 'Library/Audio/Plug-Ins/VST3/BeatSling.vst3'
        tools = home / 'Library/Application Support/BeatSling/tools'
        audio = home / 'Documents/BeatSling/Beats/user.mp3'
        audio.parent.mkdir(parents=True)
        audio.write_bytes(b'keep me')

        def run(script='Install.command', ok=True):
            result = subprocess.run(['bash', str(package / script)], env=env, text=True,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
            self.assertEqual(result.returncode == 0, ok, result.stdout)

        run()
        run()
        validate_tools(tools, 'macos-arm64')
        self.assertEqual((plugin / 'Contents/MacOS/BeatSling').read_bytes(), self.binary.read_bytes())
        # Simulate a disk failure between moving the new plug-in and its tools.
        broken = bin_dir / 'mv'
        broken.write_text('#!/bin/sh\ncase "$1" in */Install.*/tools) exit 9;; esac\nexec /bin/mv "$@"\n')
        broken.chmod(0o755)
        run(ok=False)
        broken.unlink()
        self.assertTrue((plugin / 'Contents/MacOS/BeatSling').is_file())
        validate_tools(tools, 'macos-arm64')
        (package / 'tools/qjs').write_bytes(b'corrupted')
        run(ok=False)
        validate_tools(tools, 'macos-arm64')
        run('Uninstall.command')
        self.assertFalse(plugin.exists() or tools.exists())
        self.assertEqual(audio.read_bytes(), b'keep me')
        plugin.mkdir()
        (plugin / 'unrelated').write_text('keep')
        run('Uninstall.command', ok=False)
        self.assertTrue((plugin / 'unrelated').is_file())
        plugin.rename(self.root / 'unrelated-plugin')
        plugin.symlink_to(audio.parent, target_is_directory=True)
        run('Uninstall.command', ok=False)
        self.assertEqual(audio.read_bytes(), b'keep me')
