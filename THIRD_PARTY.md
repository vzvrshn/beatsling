# Third-party components

- JUCE 7.0.12 — https://github.com/juce-framework/JUCE/tree/7.0.12 — open-source option GPL-3.0; see JUCE's LICENSE.md. Source URL and SHA-256 are pinned in CMakeLists.txt. This version supports the portable MinGW/LLVM Windows toolchain used for local builds. `cmake/JuceCompatibility.cmake` records two compatibility fixes: built-in alignof and a non-decaying array-reference constructor.
- yt-dlp — https://github.com/yt-dlp/yt-dlp — Unlicense for project source; bundled official binaries contain additional components with their own licenses. https://github.com/yt-dlp/yt-dlp/blob/master/THIRD_PARTY_LICENSES.txt
- yt-dlp-ejs — https://github.com/yt-dlp/ejs — Unlicense, with MIT/ISC components; included by official yt-dlp executables.
- QuickJS-NG — https://github.com/quickjs-ng/quickjs — MIT; the matching release's full license/copyright notices are included as tools/licenses/quickjs.txt. Deno is not distributed in the Windows package.
- The Windows plugin and separate FFmpeg helper use [LLVM-MinGW 20261215 UCRT](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215). Runtime/MinGW notices are included in `tools/licenses`; the compiler is not distributed.
- Windows conversion uses standalone **FFmpeg 8.1.4** and **LAME 4.1**. FFmpeg runs as a separate process, converts local AAC/Opus files to MP3, and decodes that MP3 to PCM for analysis. This build has no network protocols and does not include ffprobe. The audio helper is distributed under LGPL 2.1 or later for this configuration; retain the exact upstream license and copyright notices in `tools/licenses`.
- Exact FFmpeg/LAME source, license texts, build/relink script and native AAC/Opus fixtures: `tools/licenses/BeatSling-FFmpeg-8.1.4-LAME-4.1-Windows-x64-source.zip` (SHA-256 `79b042e1de537f874ec0dcd7eb8c6bba204fc388540499bfd1fc492e561897f9`). See `tools/licenses/Windows-audio-source-notice.md` and `tools/manifest.json`. On x86-64 Linux, unpack that verified archive and use the included `build-windows-audio.sh /path/to/llvm-mingw` as documented for this configuration. Distribute the matching source archive beside any public binary download.

BeatSling source and the pinned JUCE dependency source are included in source.zip. Preserve this document, LICENSE and the tools/licenses files when redistributing a ready package. Consult the corresponding upstream licenses and source/build links for the precise dependencies present in a particular build.

The network-assisted Windows distribution build does not carry the
`yt-dlp.exe` bytes in the installer. After explicit user consent, it obtains
2026.12.06 directly from the [official release](https://github.com/yt-dlp/yt-dlp/releases/tag/2026.12.06),
checks the SHA-256 in the installed runtime manifest and places the unchanged
upstream asset into `tools`. The user receives that component from its
upstream publisher. Refer to that release for its licenses and sources.
`packaging/windows/fetch_yt_dlp.cpp` is the corresponding setup fetcher source.
