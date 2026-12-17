"""Build the redistributable Windows EXE entirely from local, validated inputs."""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from scripts.package import VERSION, matches_architecture, sha256, source_archive, validate_tools

PLATFORM = "windows-x64"
DEFAULT_NAME = "BeatSling"
UPSTREAM_URL = "https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.06/yt-dlp.exe"
UPSTREAM_SHA256 = "ac8abef21e2c2a6a341cff7969b05497aad40390b22beb5ab1bd1cdcf8792df5"
UPSTREAM_SIZE = 23634477


def validate_online_manifest(manifest):
    match = [row for row in manifest["files"] if row["file"] == "yt-dlp.exe"]
    if len(match) != 1 or match[0]["source"] != UPSTREAM_URL or match[0]["sha256"] != UPSTREAM_SHA256:
        raise ValueError("The installer can only fetch its pinned official yt-dlp asset")


def runtime_copy(ignore_dir, entries):
    # The complete runtime manifest stays in the installer; its yt-dlp entry
    # becomes valid only after the standalone fetcher validates the asset.
    return {"yt-dlp.exe"} if "yt-dlp.exe" in entries else set()



def display_name(value):
    """Validate the visible brand, never a path, registry key or NSIS expression."""
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9 .-]{0,15}", value) or value != value.strip():
        raise ValueError("Use a short product name (1–16 plain letters, numbers, spaces, dots or dashes)")
    return value


def setup_icon():
    """Native multi-resolution ICO of the plug-in's four slanted pulse bars."""
    bars = ((2, 16, 4, 8), (7, 22, 12, 2), (14, 19, 17.5, 5), (21, 15, 22.5, 9))
    sizes = (16, 24, 32, 48, 64)
    directory = bytearray(struct.pack("<HHH", 0, 1, len(sizes)))
    images = bytearray()

    def inside(x, y):
        for x0, y0, x1, y1 in bars:
            dx, dy = x1 - x0, y1 - y0
            t = max(0, min(1, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
            if (x - x0 - t * dx) ** 2 + (y - y0 - t * dy) ** 2 <= 1.75 ** 2:
                return True
        return False

    for size in sizes:
        stride = ((size + 31) // 32) * 4
        mask, pixels = bytearray(stride * size), bytearray()
        for row in range(size):
            for col in range(size):
                coverage = sum(inside((col + (i + .5) / 4) * 26 / size,
                                      (size - 1 - row + (j + .5) / 4) * 26 / size - 1)
                               for i in range(4) for j in range(4))
                pixels.extend((0xff, 0xba, 0x9c, round(255 * coverage / 16)))
                if not coverage:
                    mask[row * stride + col // 8] |= 128 >> (col % 8)
        bitmap = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(pixels), 0, 0, 0, 0)
        image = bitmap + pixels + mask
        directory.extend(struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(image),
                                     6 + 16 * len(sizes) + len(images)))
        images.extend(image)
    return directory + images


def quote(value):
    """Quote a literal for .nsi source (not a shell)."""
    return '"' + str(value).replace("$", "$$").replace('"', '$\\"') + '"'


def nsis_files(staging, online=False):
    """List exact files and remove only those files and their now-empty parents."""
    base = staging / "BeatSling.vst3"
    entries = sorted((p for p in base.rglob("*") if p.is_file()), key=str)
    install, uninstall = [], []
    parents = set()

    def dest(p):
        relative = p.relative_to(staging).as_posix().replace("/", "\\").replace("$", "$$")
        return '"$INSTDIR\\' + relative + '"'

    for path in entries:
        install += ["SetOutPath " + dest(path.parent), "File " + quote(path), "IfErrors failed"]
        uninstall += ["Delete " + dest(path), "IfErrors failed"]
        parents.update(p for p in path.parents if p != base and p.is_relative_to(base))
    if online:
        helper = base / "Contents" / "Resources" / "tools" / "yt-dlp.exe"
        if helper.exists():
            raise ValueError("Online setup must never embed yt-dlp.exe")
        uninstall += ["Delete " + dest(helper), "IfErrors failed"]
    # Resources may still contain the uninstaller at this point; the main script
    # retries both Resources and Contents after explicitly removing that executable.
    uninstall += ["RMDir " + dest(p) for p in sorted(parents, key=lambda x: (-len(x.parts), str(x)))]
    return entries, install, uninstall


def build_setup(plugin, tools, compiler, output, test_mode=False, product=DEFAULT_NAME, online_cxx=None):
    product = display_name(product)
    for in_path in (plugin, tools):
        if any(p.is_symlink() for p in [in_path, *in_path.rglob("*")]):
            raise ValueError(f"Refusing a linked build input: {in_path}")
    manifest = validate_tools(tools, PLATFORM)
    if online_cxx is not None:
        validate_online_manifest(manifest)
        if not online_cxx.is_file() or (tools / "yt-dlp.exe").stat().st_size != UPSTREAM_SIZE:
            raise ValueError("Pinned compiler or upstream media downloader validation input unavailable")
    binary = plugin / "Contents" / "x86_64-win" / "BeatSling.vst3"
    if not binary.is_file() or not matches_architecture(binary, PLATFORM):
        raise ValueError("Missing or incompatible x64 VST3 binary")
    if not compiler.is_file():
        raise ValueError("Pass the local NSIS 3.13 compiler with --makensis")
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.suffix.lower() != ".exe":
        raise ValueError("Output must be an .exe")
    with tempfile.TemporaryDirectory(prefix="beatsling-installer-", dir=output.parent) as temp:
        staging = Path(temp)
        bundle = staging / "BeatSling.vst3"
        shutil.copytree(plugin, bundle)
        resources = bundle / "Contents" / "Resources"
        shutil.copytree(tools, resources / "tools", dirs_exist_ok=True,
                        ignore=runtime_copy if online_cxx is not None else None)
        legal = resources / "BeatSling-Licenses"
        legal.mkdir(parents=True, exist_ok=True)
        for name in ("LICENSE", "THIRD_PARTY.md"):
            shutil.copyfile(ROOT / name, legal / name)
        (legal / "source.zip").write_bytes(source_archive())
        entries, install, uninstall = nsis_files(staging, online=online_cxx is not None)
        for label, script in (("install", install), ("uninstall", uninstall)):
            (staging / (label + ".nsh")).write_text("\n".join(script) + "\n", encoding="utf-8-sig")
        work_exe = staging / output.name
        icon = staging / "setup.ico"
        icon.write_bytes(setup_icon())
        defines = {
            "PRODUCT": product,
            "VERSION": VERSION,
            "SETUP_ICON": icon,
            "OUTPUT_EXE": work_exe,
            "INSTALL_FILES": staging / "install.nsh",
            "UNINSTALL_FILES": staging / "uninstall.nsh",
            "PAYLOAD_KIB": (sum(p.stat().st_size for p in entries) + (UPSTREAM_SIZE if online_cxx else 0) + 1023) // 1024,
        }
        if online_cxx is not None:
            fetcher = staging / "fetch-upstream.exe"
            subprocess.run([str(online_cxx), "-std=c++17", "-O2", "-static", "-municode",
                            str(Path(__file__).with_name("fetch_yt_dlp.cpp")), "-lwinhttp", "-lbcrypt",
                            "-Wl,--no-insert-timestamp", "-o", str(fetcher)], check=True)
            if not matches_architecture(fetcher, PLATFORM):
                raise ValueError("Invalid x64 online fetcher build")
            defines["ONLINE_FETCHER"] = fetcher
        flag = "/" if os.name == "nt" else "-"
        args = [str(compiler), flag + "V2", flag + "WX", flag + "INPUTCHARSET", "UTF8"]
        args += [f"{flag}D{k}={v}" for k, v in defines.items()]
        if test_mode:
            args += [flag + "DTEST_MODE"]
        args += [str(Path(__file__).resolve().with_name("BeatSling.nsi"))]
        subprocess.run(args, check=True)
        if not work_exe.is_file() or work_exe.stat().st_size < 1_000_000:
            raise RuntimeError("Installer output missing or implausibly short")
        os.replace(work_exe, output)
    output.with_suffix(".exe.sha256").write_text(f"{sha256(output)}  {output.name}\n", encoding="ascii")
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plugin", required=True, type=Path)
    parser.add_argument("--tools", required=True, type=Path)
    parser.add_argument("--makensis", required=True, type=Path)
    parser.add_argument("--product", default=DEFAULT_NAME, type=display_name,
                        help="Display name only; preserve existing VST3 and upgrade identity")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--test-mode", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--online-cxx", type=Path, help="Build one EXE without yt-dlp bytes; fetch pinned upstream asset with explicit install-time consent")
    options = parser.parse_args()
    default = (ROOT / ".tooling/installer-test/BeatSling-CustomPath-Test.exe" if options.test_mode
               else ROOT / "dist" / f"{options.product}-{VERSION}-Windows-x64-Classic-Setup.exe")
    print(build_setup(options.plugin.resolve(), options.tools.resolve(), options.makensis.resolve(),
                      (options.output or default).resolve(), options.test_mode, options.product,
                      options.online_cxx.absolute() if options.online_cxx else None))


if __name__ == "__main__":
    main()
