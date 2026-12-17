# Windows x64 setup

The single BeatSling EXE installs the VST3 offline using the standard Windows-style NSIS wizard. Leave the default folder or select **Browse…** / **Обзор…**, then choose **Install** / **Установить**. Close the setup after it finishes. Windows selects English or Russian automatically. Keep your DAW closed while installing or uninstalling. A rescan is needed afterwards.

This installer registers **BeatSling** with its own VST3 identity and leaves earlier plug-ins in place. The EXE includes the three runtime tools and their notices, VST3 resources, corresponding source archive and a registered Windows uninstaller. Setup requires administrator approval; the default is the Windows x64 Common Files VST3 directory.

- **FL Studio:** Keep the default path. Image-Line's [VST3 installation guide](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm#InstallVST) lists the exact VST3 locations FL Studio scans; arbitrary custom folders are not supported.
- **Ableton Live:** Keep the default path, or select a custom folder in setup and configure that same folder under **VST3 Plug-In Custom Folder** in Live. See [Ableton's Windows plug-in guide](https://help.ableton.com/hc/en-us/articles/209071729-Using-VST-plug-ins-on-Windows).
- Moving an installed product to another location requires uninstalling first so the same VST3 does not load twice.
- If the old ZIP release was manually placed in a host's scanned folders, remove that legacy copy separately to avoid duplicates. The setup does not remove another installation or downloaded beats.
- If the setup is not Authenticode-signed, Windows may show an unknown-publisher or SmartScreen warning. Do not treat a checksum as a digital signature.

## Build locally

Use a fresh Windows x64 VST3 build and the validated Windows tool directory. Requires Python 3.12 and the portable [NSIS 3.13 ZIP](https://sourceforge.net/projects/nsis/files/NSIS%203/3.13/nsis-3.13.zip/download), SHA-256 `ba63dffc4410ee89193e1cb5a41989991bd77c61068da17e3156d136b7b0b3d8`. Extract it locally; no machine-wide compiler installation is needed.

```powershell
$python = uv python find 3.12
& $python packaging/windows/build_setup.py  --plugin 'build-windows/BeatSling_artefacts/Release/VST3/BeatSling.vst3' `
    --tools '.cache/tools/windows-x64-quickjs' `
    --makensis '.tooling/nsis-compiler/nsis-3.13/makensis.exe'
```

Keep the pinned JUCE 7.0.12 source tarball in `.tooling/JUCE-7.0.12.tar.gz` (its digest is checked by `scripts/package.py`) or the fetched source in `build*/_deps/juce-src`. The output is `dist/BeatSling-0.1.1-Windows-x64-Classic-Setup.exe`, with SHA-256 alongside. A Linux build host can package an already-tested Windows VST3 with NSIS 3.13 (`--makensis /usr/bin/makensis`) and Python 3.12. No UI dependency is needed beyond the standard NSIS distribution.

- `--product` controls the visible brand. It does **not** change VST3 IDs, paths, the existing registry key, or the user's audio directory.
- For unattended setup, `/S` is case-sensitive. If overriding the install directory, `/D=C:\Custom Folder\VST3` must be the last argument, with no quotes around the path, even if it contains spaces.
- For a non-elevated smoke test, add `--test-mode` and invoke `tests/smoke_nsis.ps1 -Installer .tooling/installer-test/BeatSling-CustomPath-Test.exe -BuiltPlugin <verified-vst3-bundle> -Tools <validated-tools-folder>`. This uses a separate HKCU test key and a generated folder, and verifies the duplicate guard, runtime and VST3 hashes, source, notices and uninstall. **Never distribute the test build.** It does not validate production elevation, host discovery or SmartScreen.

### Network-assisted one-EXE candidate for distribution

Use the usual validated pinned runtime and VST3 inputs, and add
`--online-cxx <LLVM-MinGW/bin/x86_64-w64-mingw32-clang++>` to the build
command. The builder compiles the bundled WinHTTP fetcher from the adjacent
source and omits the official yt-dlp binary from the resulting EXE. The
validated upstream binary is a build-time input only. Use LLVM-MinGW
20261215 UCRT to build the fetcher and keep its corresponding license notices.

The wizard asks the user before accessing GitHub. It downloads the pinned
yt-dlp 2026.12.06 official release (23.6 MB, SHA-256 verified); internet
access is required. The downloaded file is not executed during setup.
Declining or a download/hash failure leaves installed plug-in files untouched.
For unattended installation, explicitly pass `/S /DOWNLOADYTDLP=YES`; leaving
out the opt-in returns exit code 2 before downloads or writes. Keep `/D=...`
last when specifying an optional destination. If GitHub is inaccessible,
this candidate cannot install; it does not switch mirrors or disable security
checks. Existing old-version installations and their projects are not migrated.
