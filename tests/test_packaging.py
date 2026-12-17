import hashlib
import json
import struct
import shutil
import tempfile
import unittest
import zipfile
from pathlib import Path
from scripts.package import build_package, validate_tools


def pe():
    data = bytearray(128)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 60, 64)
    data[64:68] = b'PE\0\0'
    struct.pack_into('<H', data, 68, 0x8664)
    return bytes(data)


class PackagingTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.tools = self.root / 'tools'
        self.tools.mkdir()
        entries = []
        for name in ['yt-dlp.exe', 'ffmpeg.exe', 'qjs.exe']:
            data = pe()
            (self.tools / name).write_bytes(data)
            entries.append({'file': name, 'sha256': hashlib.sha256(data).hexdigest(), 'source': 'https://example.test/tool', 'version': 'test'})
        for name in ['yt-dlp.txt', 'yt-dlp-third-party.txt', 'quickjs.txt', 'ffmpeg-build.txt', 'FFmpeg-LICENSE.txt']:
            target = self.tools / 'licenses' / name
            target.parent.mkdir(exist_ok=True)
            data = b'notice fixture'
            target.write_bytes(data)
            entries.append({'file': 'licenses/' + name, 'sha256': hashlib.sha256(data).hexdigest(), 'source': 'fixture', 'version': 'test'})
        self.manifest = {'platform': 'windows-x64', 'files': entries}
        self.write_manifest()
        self.plugin = self.root / 'BeatSling.vst3'
        binary = self.plugin / 'Contents' / 'x86_64-win' / 'BeatSling.vst3'
        binary.parent.mkdir(parents=True)
        binary.write_bytes(pe())

    def write_manifest(self):
        (self.tools / 'manifest.json').write_text(json.dumps(self.manifest))

    def test_missing_tool_rejected(self):
        (self.tools / 'qjs.exe').unlink()
        with self.assertRaises(ValueError):
            validate_tools(self.tools, 'windows-x64')

    def test_wrong_hash_rejected(self):
        (self.tools / 'ffmpeg.exe').write_bytes(b'changed')
        with self.assertRaises(ValueError):
            validate_tools(self.tools, 'windows-x64')

    def test_wrong_platform_rejected(self):
        with self.assertRaises(ValueError):
            validate_tools(self.tools, 'macos-arm64')

    def test_missing_dependency_notices_rejected(self):
        # A collection of runnable binaries alone is not a distributable bundle.
        self.manifest['files'] = [entry for entry in self.manifest['files'] if not entry['file'].startswith('licenses/')]
        self.assertTrue((self.tools / 'licenses').resolve().is_relative_to(self.root.resolve()))
        shutil.rmtree(self.tools / 'licenses')
        self.write_manifest()
        with self.assertRaises(ValueError):
            validate_tools(self.tools, 'windows-x64')

    def test_manifest_path_escape_rejected(self):
        self.manifest['files'][0]['file'] = '../outside.exe'
        self.write_manifest()
        with self.assertRaises(ValueError):
            validate_tools(self.tools, 'windows-x64')

    def test_incomplete_plugin_rejected(self):
        binary = self.plugin / 'Contents' / 'x86_64-win' / 'BeatSling.vst3'
        binary.unlink()
        with self.assertRaises(ValueError):
            build_package(self.plugin, self.tools, 'windows-x64', self.root / 'dist')

    def test_package_contains_runtime_installers_and_sources(self):
        archive = build_package(self.plugin, self.tools, 'windows-x64', self.root / 'dist')
        with zipfile.ZipFile(archive) as z:
            names = z.namelist()
        for suffix in ['tools/qjs.exe', 'tools/manifest.json', 'install.cmd', 'install.ps1', 'uninstall.ps1', 'README.md', 'source.zip', 'THIRD_PARTY.md']:
            self.assertTrue(any(x.endswith('/' + suffix) for x in names), suffix)
        self.assertTrue(archive.with_suffix('.zip.sha256').is_file())


if __name__ == '__main__':
    unittest.main()
