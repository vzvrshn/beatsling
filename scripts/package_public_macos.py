"""Public Apple Silicon distribution, with no redistributed yt-dlp executable."""
import argparse
import hashlib
import json
import re
import stat
import tempfile
import zipfile
from pathlib import Path

from scripts.package import ROOT, VERSION, matches_architecture, sha256, source_archive, validate_mac_bundle

PLATFORM = 'macos-arm64'
RELEASE = '2026.12.12'
PIN = '1f5896e8d8f6a29c97ce1b9831923284cbe852d086a52b9d7286065e5bbed619'
SIZE = 37929376
URL = f'https://github.com/yt-dlp/yt-dlp/releases/download/{RELEASE}/yt-dlp_macos'
KIT_PIN = '012e081ee192f17fa206784838f4b8f7a82e65b871e6a69bc682d82030e076e8'
REJECTED_PRIVATE_FFMPEG = 'faf619c243d8314fc2d7c29272121c3da2f7d660bb6f4fa6ad33515e930f57a2'
KIT_NAME = 'BeatSling-FFmpeg-8.1.4-LAME-4.1-Mac-Apple-Silicon-source.zip'
SCRIPT_ROOT = ROOT / 'packaging/macos-public'
ZIP_EXECUTABLES = {
    'Install BeatSling.command', 'Support/Install.command', 'Support/Uninstall.command',
    'Support/tools/ffmpeg', 'Support/tools/qjs', 'Support/BeatSling.vst3/Contents/MacOS/BeatSling',
}
EXPECTED_NOTICE_NAMES = {'FFmpeg-COPYING.LGPLv2.1', 'lame.txt', 'quickjs.txt', 'ffmpeg-build.txt'}


def inspect_source_kit(kit):
    if not kit.is_file() or kit.is_symlink() or sha256(kit) != KIT_PIN:
        raise ValueError('The FFmpeg/LAME corresponding source kit must match its exact audited SHA-256')


def pack_release(plugin, tools, source_kit, output):
    plugin, tools, source_kit, output = map(Path, (plugin, tools, source_kit, output))
    inspect_source_kit(source_kit)
    validate_mac_bundle(plugin, tools)
    if plugin.name != 'BeatSling.vst3':
        raise ValueError('Expected the BeatSling VST3 bundle')
    plugin_binary = plugin / 'Contents/MacOS/BeatSling'
    if not plugin_binary.is_file() or not matches_architecture(plugin_binary, PLATFORM):
        raise ValueError('A compiled Apple Silicon VST3 is required')

    existing = {p.relative_to(tools).as_posix() for p in tools.rglob('*') if p.is_file()}
    if any('yt-dlp' in relative.casefold() for relative in existing):
        raise ValueError('The public runtime input must not contain yt-dlp')
    expected = {'ffmpeg', 'qjs'} | {'licenses/' + name for name in EXPECTED_NOTICE_NAMES}
    if existing != expected:
        raise ValueError(f'Provide only ffmpeg, qjs and the required notices; missing or extra: {sorted(existing ^ expected)}')
    for exe in ('ffmpeg', 'qjs'):
        if not matches_architecture(tools / exe, PLATFORM):
            raise ValueError(f'Not an Apple Silicon executable: {exe}')
    for notice in EXPECTED_NOTICE_NAMES:
        if not (tools / 'licenses' / notice).stat().st_size:
            raise ValueError(f'Empty notice: {notice}')
    receipt = (tools / 'licenses/ffmpeg-build.txt').read_text(encoding='utf-8')
    if not re.search(r'ffmpeg version (?:n)?8\.1\.4\b', receipt, flags=re.I):
        raise ValueError('Include the exact FFmpeg 8.1.4 build/license receipt')

    ffmpeg = (tools / 'ffmpeg').read_bytes()
    ffmpeg_digest = hashlib.sha256(ffmpeg).hexdigest()
    if ffmpeg_digest == REJECTED_PRIVATE_FFMPEG or any(
        marker in ffmpeg or marker.decode() in receipt
        for marker in (b'/private/var/folders/', b'/workspace/scratch/', b'/Users/')
    ):
        raise ValueError('Private build paths in FFmpeg output; use the sanitized native source kit')

    installer = (SCRIPT_ROOT / 'Install.command').read_text()
    if any(token not in installer for token in (RELEASE, PIN, str(SIZE))):
        raise ValueError('Installer asset pin differs from release manifest')
    checksums = {}
    manifest_rows = [
        {'file': 'yt-dlp', 'version': RELEASE, 'source': URL, 'sha256': PIN, 'bytes': SIZE,
         'delivery': 'explicit consent, direct download at install time'},
        {'file': 'ffmpeg', 'version': '8.1.4 + LAME 4.1', 'source': KIT_NAME,
         'source_sha256': KIT_PIN, 'sha256': ffmpeg_digest},
        {'file': 'qjs', 'version': '0.18.0', 'source': 'https://github.com/quickjs-ng/quickjs/tree/v0.18.0',
         'sha256': sha256(tools / 'qjs')},
    ]
    for rel in sorted(existing - {'ffmpeg', 'qjs'}):
        manifest_rows.append({'file': rel, 'sha256': sha256(tools / rel)})

    output.mkdir(parents=True, exist_ok=True)
    name = f'BeatSling-{VERSION}-Mac-Apple-Silicon.zip'
    archive = output / name
    top = 'BeatSling - Mac'
    with tempfile.TemporaryDirectory(dir=output) as temp:
        staging = Path(temp) / name
        with zipfile.ZipFile(staging, 'w', zipfile.ZIP_DEFLATED) as z:
            def write(rel, data):
                info = zipfile.ZipInfo(f'{top}/{rel}')
                info.create_system = 3
                mode = 0o755 if rel in ZIP_EXECUTABLES else 0o644
                info.external_attr = (stat.S_IFREG | mode) << 16
                z.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED)

            def payload(rel, data):
                if any(c in rel for c in ('\r', '\n', '\\')):
                    raise ValueError('Unsafe macOS package filename')
                checksums[rel] = hashlib.sha256(data).hexdigest()
                write('Support/' + rel, data)

            write('Start Here.html', (SCRIPT_ROOT / 'Start Here.html').read_bytes())
            write('Install BeatSling.command', (SCRIPT_ROOT / 'Install BeatSling.command').read_bytes())
            write('Support/Install.command', installer.encode())
            write('Support/MACOS-PUBLIC.md', (SCRIPT_ROOT / 'MACOS-PUBLIC.md').read_bytes())
            for f in ('Uninstall.command', 'mac-common.sh'):
                write('Support/' + f, (ROOT / 'packaging/macos' / f).read_bytes())
            for f in ('LICENSE', 'THIRD_PARTY.md'):
                write('Support/' + f, (ROOT / f).read_bytes())
            write('Support/ARCH', b'arm64\n')
            write('Support/source.zip', source_archive())
            write('Support/' + KIT_NAME, source_kit.read_bytes())
            for path in sorted(plugin.rglob('*')):
                if path.is_file() and path.name != '.DS_Store':
                    payload(plugin.name + '/' + path.relative_to(plugin).as_posix(), path.read_bytes())
            for rel in sorted(existing):
                payload('tools/' + rel, (tools / rel).read_bytes())
            payload('tools/manifest.json', json.dumps(
                {'platform': PLATFORM, 'files': manifest_rows}, indent=2).encode())
            write('Support/SHA256SUMS', ''.join(
                f'{checksums[rel]}  {rel}\n' for rel in sorted(checksums)).encode())
        staging.replace(archive)
    archive.with_suffix('.zip.sha256').write_text(sha256(archive) + '  ' + name + '\n', encoding='ascii')
    return archive


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plugin', required=True, type=Path)
    parser.add_argument('--tools', required=True, type=Path, help='Fresh path-sanitized ffmpeg, qjs, required notices; no extra binaries.')
    parser.add_argument('--source-kit', required=True, type=Path, help=KIT_NAME)
    parser.add_argument('--output', type=Path, default=ROOT / 'dist-public')
    args = parser.parse_args()
    print(pack_release(args.plugin, args.tools, args.source_kit, args.output))
