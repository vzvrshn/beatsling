"""Assemble an installable package; refuse incomplete or mismatched inputs."""
import argparse
import hashlib
import io
import json
import os
import plistlib
import stat
import struct
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VERSION = '0.1.1'
PLATFORMS = ('windows-x64', 'macos-x64', 'macos-arm64')


def sha256(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def matches_architecture(path, platform):
    with Path(path).open('rb') as f:
        data = f.read(4096)
    if platform == 'windows-x64':
        if len(data) < 64 or data[:2] != b'MZ':
            return False
        offset = struct.unpack_from('<I', data, 60)[0]
        return (offset + 6 <= len(data) and data[offset:offset+4] == b'PE\0\0'
                and struct.unpack_from('<H', data, offset+4)[0] == 0x8664)
    desired = 0x0100000C if platform == 'macos-arm64' else 0x01000007
    if len(data) >= 8 and data[:4] == b'\xcf\xfa\xed\xfe':
        return struct.unpack_from('<I', data, 4)[0] == desired
    if len(data) >= 8 and data[:4] in (b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf'):
        count = struct.unpack_from('>I', data, 4)[0]
        width = 32 if data[:4] == b'\xca\xfe\xba\xbf' else 20
        return any(8+i*width+4 <= len(data) and struct.unpack_from('>I', data, 8+i*width)[0] == desired
                   for i in range(min(count, 20)))
    return False


def validate_tools(tools, platform):
    tools = Path(tools).resolve()
    if platform not in PLATFORMS:
        raise ValueError('Unknown platform')
    try:
        manifest = json.loads((tools / 'manifest.json').read_text(encoding='utf-8'))
    except (OSError, ValueError) as e:
        raise ValueError('Missing or invalid tools manifest') from e
    if manifest.get('platform') != platform:
        raise ValueError('Tools platform does not match package')
    listed = set()
    for entry in manifest.get('files', []):
        name = entry.get('file', '')
        path = (tools / name).resolve()
        if not name or Path(name).is_absolute() or '..' in Path(name).parts or not path.is_relative_to(tools):
            raise ValueError('Unsafe manifest path')
        if name in listed or not path.is_file() or sha256(path) != entry.get('sha256'):
            raise ValueError('Missing, duplicate or corrupted tool: ' + name)
        listed.add(name)
    suffix = '.exe' if platform.startswith('windows') else ''
    for name in ['yt-dlp' + suffix, 'ffmpeg' + suffix, 'qjs' + suffix]:
        if name not in listed or not matches_architecture(tools / name, platform):
            raise ValueError('Missing tool or wrong architecture: ' + name)
    for name in ['licenses/yt-dlp.txt', 'licenses/yt-dlp-third-party.txt', 'licenses/quickjs.txt', 'licenses/ffmpeg-build.txt']:
        if name not in listed or (tools / name).stat().st_size == 0:
            raise ValueError('Missing bundled dependency notice: ' + name)
    if not any(name.startswith('licenses/FFmpeg-') for name in listed):
        raise ValueError('Missing FFmpeg distribution license')
    # Unlisted files would bypass integrity checking (notably macOS dylibs).
    actual = {p.relative_to(tools).as_posix() for p in tools.rglob('*') if p.is_file()}
    if actual != listed | {'manifest.json'}:
        raise ValueError('Unlisted runtime files in tools directory')
    if platform.startswith('macos'):
        for name in sorted(listed):
            if name.endswith('.dylib') and not matches_architecture(tools / name, platform):
                raise ValueError('Wrong dylib architecture: ' + name)
    return manifest


def validate_mac_bundle(plugin, tools):
    for base in (plugin, tools):
        if base.is_symlink() or any(p.is_symlink() for p in base.rglob('*')):
            raise ValueError('Do not package symbolic links in a macOS payload')
    try:
        info = plistlib.loads((plugin / 'Contents/Info.plist').read_bytes())
    except (OSError, ValueError, plistlib.InvalidFileException) as exc:
        raise ValueError('Missing or invalid VST3 Info.plist') from exc
    if not isinstance(info, dict) or info.get('CFBundleExecutable') != 'BeatSling' or \
            info.get('CFBundleIdentifier') != 'audio.beatsling.plugin':
        raise ValueError('Unexpected VST3 identity in Info.plist')


def source_archive():
    data = io.BytesIO()
    with zipfile.ZipFile(data, 'w', zipfile.ZIP_DEFLATED) as z:
        for folder in ['Source', 'tests', 'scripts', 'packaging', 'docs', '.github', 'cmake']:
            for path in (ROOT / folder).rglob('*'):
                if path.is_file() and '__pycache__' not in path.parts:
                    z.write(path, 'BeatSling/' + path.relative_to(ROOT).as_posix())
        for name in ['CMakeLists.txt', 'README.md', 'LICENSE', 'THIRD_PARTY.md', '.gitignore', '.gitattributes']:
            if (ROOT / name).is_file():
                z.write(ROOT / name, 'BeatSling/' + name)
        juce_archive = ROOT / '.tooling/JUCE-7.0.12.tar.gz'
        if not juce_archive.is_file():
            juce_archive = ROOT / 'third_party/JUCE-7.0.12.tar.gz'
        if juce_archive.is_file():
            if sha256(juce_archive) != '94e3b35e1990cd67f59736bb5e1eff1cfd9590b16fea82696f309a8f59452434':
                raise ValueError('JUCE source archive checksum mismatch')
            z.write(juce_archive, 'BeatSling/third_party/JUCE-7.0.12.tar.gz')
        else:
            sources = list(ROOT.glob('build*/_deps/juce-src'))
            if not sources:
                raise ValueError('Include the pinned JUCE dependency source before packaging')
            for path in sources[0].rglob('*'):
                if path.is_file() and '.git' not in path.relative_to(sources[0]).parts:
                    z.write(path, 'BeatSling/third_party/JUCE/' + path.relative_to(sources[0]).as_posix())
    return data.getvalue()


def build_package(plugin, tools, platform, output):
    plugin, tools, output = Path(plugin), Path(tools), Path(output)
    is_mac = platform.startswith('macos-')
    if is_mac:
        validate_mac_bundle(plugin, tools)
    validate_tools(tools, platform)
    binary = plugin / ('Contents/x86_64-win/BeatSling.vst3' if platform.startswith('windows') else 'Contents/MacOS/BeatSling')
    if not binary.is_file() or not matches_architecture(binary, platform):
        raise ValueError('Missing or incompatible compiled VST3')
    installer_dir = ROOT / 'packaging' / ('windows' if platform.startswith('windows') else 'macos')
    required = ['install.cmd', 'install.ps1', 'uninstall.ps1'] if platform.startswith('windows') else ['Install.command', 'Uninstall.command', 'mac-common.sh', 'MACOS.md']
    for name in required:
        if not (installer_dir / name).is_file():
            raise ValueError('Missing installer: ' + name)
    output.mkdir(parents=True, exist_ok=True)
    name = f'BeatSling-{VERSION}-{platform}'
    archive = output / (name + '.zip')
    staging = output / (name + '.zip.partial')
    with zipfile.ZipFile(staging, 'w', zipfile.ZIP_DEFLATED) as z:
        checksums = {}
        for base, prefix in [(plugin, 'BeatSling.vst3'), (tools, 'tools')]:
            for path in base.rglob('*'):
                if path.is_file():
                    relative = prefix + '/' + path.relative_to(base).as_posix()
                    if is_mac:
                        if any(c in relative for c in ('\r', '\n', '\\')):
                            raise ValueError('Unsafe macOS package filename')
                        checksums[relative] = sha256(path)
                    z.write(path, name + '/' + relative)
        for item in required + ['README.md', 'LICENSE', 'THIRD_PARTY.md']:
            path = installer_dir / item if item in required else ROOT / item
            z.write(path, name + '/' + item)
        z.writestr(name + '/source.zip', source_archive())
        if is_mac:
            z.writestr(name + '/SHA256SUMS', ''.join(
                f'{checksums[rel]}  {rel}\n' for rel in sorted(checksums)))
            z.writestr(name + '/ARCH', 'arm64\n' if platform == 'macos-arm64' else 'x86_64\n')
            executables = {'Install.command', 'Uninstall.command', 'tools/yt-dlp', 'tools/ffmpeg',
                           'tools/qjs', 'BeatSling.vst3/Contents/MacOS/BeatSling'}
            for info in z.filelist:
                if info.filename.split('/', 1)[1] in executables or info.filename.endswith('.dylib'):
                    info.create_system = 3
                    info.external_attr = (stat.S_IFREG | 0o755) << 16
    os.replace(staging, archive)
    archive.with_suffix('.zip.sha256').write_text(sha256(archive) + '  ' + archive.name + '\n', encoding='ascii')
    return archive


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--plugin', required=True, type=Path)
    ap.add_argument('--tools', required=True, type=Path)
    ap.add_argument('--platform', required=True, choices=PLATFORMS)
    ap.add_argument('--output', type=Path, default=ROOT / 'dist')
    args = ap.parse_args()
    print(build_package(args.plugin, args.tools, args.platform, args.output))
