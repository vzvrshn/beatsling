"""Private native Mac preview. Pin downloads; never run brew install on the user's behalf."""
import argparse
import json
import os
import platform as host
import shutil
import subprocess
import tarfile
import tempfile
from pathlib import Path

from scripts.package import ROOT, matches_architecture, sha256
from scripts.write_manifest import write_manifest

YTDLP = '2026.12.12'
QJS = '0.18.0'
PINS = {
    'yt-dlp_macos': (
        f'https://github.com/yt-dlp/yt-dlp/releases/download/{YTDLP}/yt-dlp_macos',
        '1f5896e8d8f6a29c97ce1b9831923284cbe852d086a52b9d7286065e5bbed619'),
    'yt-dlp.txt': (
        f'https://raw.githubusercontent.com/yt-dlp/yt-dlp/{YTDLP}/LICENSE',
        '7e12e5df4bae12cb21581ba157ced20e1986a0508dd10d0e8a4ab9a4cf94e85c'),
    'yt-dlp-third-party.txt': (
        f'https://raw.githubusercontent.com/yt-dlp/yt-dlp/{YTDLP}/THIRD_PARTY_LICENSES.txt',
        '510233b06ab5222b087d3384ac82ee3f369fde9991fb71e08175d88b72383584'),
    'quickjs-source.tar.gz': (
        f'https://codeload.github.com/quickjs-ng/quickjs/tar.gz/refs/tags/v{QJS}',
        '28bcd89aa3683fd2a946537e5ce3f11cc46b5cbf3383c7561aaef3df5ff9f1dd'),
}


def pinned(name, cache):
    url, digest = PINS[name]
    cache.mkdir(parents=True, exist_ok=True)
    file = cache / name
    if file.is_file() and sha256(file) == digest:
        return file
    with tempfile.TemporaryDirectory(dir=cache) as temp:
        partial = Path(temp) / name
        subprocess.run(['curl', '--fail', '--location', '--retry', '2', '--max-time', '240',
                        '--proto', '=https', '--proto-redir', '=https', '-o', partial, url], check=True)
        if sha256(partial) != digest:
            raise RuntimeError(f'Checksum failed: {name}. Do not use this download.')
        partial.replace(file)
    return file


def build_quickjs(archive, tools, arch):
    # The upstream v0.18.0 Mach-O executables target macOS 26. Build for our own floor.
    if sha256(archive) != PINS['quickjs-source.tar.gz'][1]:
        raise RuntimeError('QuickJS archive did not match its pin')
    with tempfile.TemporaryDirectory() as temp:
        with tarfile.open(archive, 'r:gz') as source:
            source.extractall(temp, filter='data')
        src, build = Path(temp) / f'quickjs-{QJS}', Path(temp) / 'build'
        options = ['-DCMAKE_OSX_ARCHITECTURES=' + arch, '-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0'] if arch else []
        subprocess.run(['cmake', '-S', src, '-B', build, '-G', 'Unix Makefiles', '-DCMAKE_BUILD_TYPE=Release',
                        '-DBUILD_SHARED_LIBS=OFF', '-DQJS_ENABLE_INSTALL=OFF', *options], check=True)
        subprocess.run(['cmake', '--build', build, '--target', 'qjs_exe', '--parallel', '2'], check=True)
        shutil.copyfile(build / 'qjs', tools / 'qjs')
        shutil.copyfile(src / 'LICENSE', tools / 'licenses/quickjs.txt')


def audit_ffmpeg(path, tools):
    """Fail if the copy still loads non-system code outside our private lib folder."""
    lines = subprocess.check_output(['otool', '-L', path], text=True).splitlines()
    # A dylib's first line after the filename is its own install ID.
    for line in lines[2 if path.suffix == '.dylib' else 1:]:
        dep = line.strip().split(' (compatibility version')[0]
        if dep.startswith(('/usr/lib/', '/System/Library/')):
            continue
        if not dep.startswith('@executable_path/lib/'):
            raise RuntimeError(f'Unresolved dependency of {path.name}: {dep}')
        lib = (tools / dep.removeprefix('@executable_path/')).resolve()
        if not lib.is_relative_to((tools / 'lib').resolve()) or not lib.is_file():
            raise RuntimeError(f'Missing dependency of {path.name}: {dep}')


def prepare_macos(output, target):
    if host.system() != 'Darwin':
        raise RuntimeError('macOS tools must be prepared and verified on a Mac')
    arch = host.machine()
    if {'arm64': 'macos-arm64', 'x86_64': 'macos-x64'}.get(arch) != target:
        raise RuntimeError('Build on a native Mac matching the requested package')
    if output.exists() or output.is_symlink():
        raise RuntimeError('Use a new empty destination for each preview')
    output.parent.mkdir(parents=True, exist_ok=True)
    cache = ROOT / '.tooling/mac-pins'
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        tools = Path(temp) / 'tools'
        licenses = tools / 'licenses'
        licenses.mkdir(parents=True)
        shutil.copyfile(pinned('yt-dlp_macos', cache), tools / 'yt-dlp')
        for name in ['yt-dlp.txt', 'yt-dlp-third-party.txt']:
            shutil.copyfile(pinned(name, cache), licenses / name)
        build_quickjs(pinned('quickjs-source.tar.gz', cache), tools, arch)

        prefix = Path(subprocess.check_output(['brew', '--prefix', 'ffmpeg'], text=True).strip()).resolve()
        ff = tools / 'ffmpeg'
        shutil.copyfile(prefix / 'bin/ffmpeg', ff)
        ff.chmod(0o755)
        for notice in prefix.iterdir():
            if notice.is_file() and notice.name.upper().startswith(('LICENSE', 'COPYING')):
                shutil.copyfile(notice, licenses / ('FFmpeg-' + notice.name))
        if not list(licenses.glob('FFmpeg-*')):
            raise RuntimeError('The FFmpeg build lacks a license file. Do not redistribute.')
        # Only the FFmpeg formula, never the owner's full Homebrew inventory.
        formula = json.loads(subprocess.check_output(['brew', 'info', '--json=v2', 'ffmpeg']))['formulae'][0]
        (licenses / 'ffmpeg-formula.json').write_text(json.dumps(
            {key: formula[key] for key in ['name', 'versions', 'urls', 'license']}, indent=2))
        subprocess.run(['dylibbundler', '-b', '-cd', '-x', './ffmpeg', '-d', './lib/',
                        '-p', '@executable_path/lib/'], cwd=tools, check=True, stdin=subprocess.DEVNULL)
        libraries = sorted((tools / 'lib').rglob('*.dylib'))
        if not libraries:
            raise RuntimeError('No Homebrew FFmpeg libraries were relocated')
        for path in libraries + [ff, tools / 'qjs', tools / 'yt-dlp']:
            if path.is_symlink() or not matches_architecture(path, target):
                raise RuntimeError(f'Unsupported binary: {path.name}')
            if path == ff or path.suffix == '.dylib':
                audit_ffmpeg(path, tools)
            path.chmod(0o755)
            verify = ['codesign', '--verify', '--strict', path]
            # Preserve a valid pre-existing signature on the official yt-dlp binary.
            if path.name != 'yt-dlp' or subprocess.run(verify, stderr=subprocess.DEVNULL).returncode:
                subprocess.run(['codesign', '--force', '--sign', '-', '--timestamp=none', path], check=True)
            subprocess.run(verify, check=True)
        (licenses / 'ffmpeg-build.txt').write_bytes(subprocess.check_output([ff, '-L'], stderr=subprocess.STDOUT))
        sources = {
            'yt-dlp': {'source': PINS['yt-dlp_macos'][0], 'version': YTDLP,
                       'archive_sha256': PINS['yt-dlp_macos'][1]},
            'qjs': {'source': PINS['quickjs-source.tar.gz'][0], 'version': QJS,
                    'archive_sha256': PINS['quickjs-source.tar.gz'][1]},
            'ffmpeg': {'source': 'https://formulae.brew.sh/formula/ffmpeg', 'version': prefix.name},
            'default': {'source': 'Private Mac runtime. See MACOS.md and licenses/', 'version': 'preview'},
        }
        (licenses / 'sources.json').write_text(json.dumps(sources, indent=2))
        write_manifest(tools, target, sources)
        tools.rename(output)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--platform', required=True, choices=['windows-x64', 'macos-x64', 'macos-arm64'])
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    if args.platform == 'windows-x64':
        raise SystemExit('Use scripts/fetch-tools-windows.ps1 on Windows')
    prepare_macos(args.output.absolute(), args.platform)
