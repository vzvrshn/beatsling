#!/bin/bash
# bash scripts/build-macos.sh [native|arm64|x86_64|universal] [--preview]
# The optional preview is a private package for the build Mac, not a public release.
set -euo pipefail
cd -- "$(dirname -- "$0")/.."
fail() { printf '%s\n' "$*" >&2; exit 1; }
[[ "$(uname -s)" == Darwin ]] || fail 'Build this target on macOS, not Windows or Linux.'
host="$(uname -m)"
arch="$host"
preview=no
for arg in "$@"; do
    case "$arg" in
        native) arch="$host" ;;
        arm64|x86_64|universal) arch="$arg" ;;
        --preview) preview=yes ;;
        *) fail 'Use: bash scripts/build-macos.sh [native|arm64|x86_64|universal] [--preview]' ;;
    esac
done
[[ "$host" == arm64 || "$host" == x86_64 ]] || fail 'Unsupported Mac architecture.'
[[ "$arch" == "$host" || "$arch" == universal ]] || fail 'Use the native Mac or a universal build for runnable tests.'
if [[ "$host" == x86_64 && "$(sysctl -in sysctl.proc_translated 2>/dev/null || true)" == 1 ]]; then
    fail 'Open a native Terminal session rather than Rosetta.'
fi
for tool in cmake ctest codesign xcrun curl shasum; do
    command -v "$tool" >/dev/null || fail "Missing $tool. See packaging/macos/MACOS.md."
done
xcrun --find clang++ >/dev/null || fail 'Install the Apple Command Line Tools first.'
if [[ "$preview" == yes ]]; then
    for tool in brew python3 dylibbundler otool; do
        command -v "$tool" >/dev/null || fail "Missing $tool. See packaging/macos/MACOS.md."
    done
    python3 -c 'import sys; sys.exit(sys.version_info < (3,12))' || fail 'Use Python 3.12+ for packaging.'
    [[ -x "$(brew --prefix ffmpeg)/bin/ffmpeg" ]] || fail 'Install the Homebrew ffmpeg formula first.'
fi

build="$PWD/build-macos-$arch"
archs="$arch"
if [[ "$arch" == universal ]]; then archs='arm64;x86_64'; fi
# JUCE 7's nested juceaide configure does not inherit the parent CMake cache.
# Apple SDK 15+ marks the legacy screen-capture function unavailable at target 15.
export MACOSX_DEPLOYMENT_TARGET=13.0
mkdir -p "$build/deps" .tooling
archive="$PWD/.tooling/JUCE-7.0.12.tar.gz"
if [[ ! -f "$archive" ]]; then
    if [[ -f third_party/JUCE-7.0.12.tar.gz ]]; then
        cp third_party/JUCE-7.0.12.tar.gz "$archive"
    else
        curl --fail --location --retry 2 --max-time 240 --proto '=https' --proto-redir '=https' \
            -o "$archive.partial" https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/7.0.12
        mv "$archive.partial" "$archive"
    fi
fi
printf '%s  %s\n' '94e3b35e1990cd67f59736bb5e1eff1cfd9590b16fea82696f309a8f59452434' "$archive" |
    shasum -a 256 -c - || fail 'JUCE checksum mismatch. Do not use this archive.'
tar -xzf "$archive" -C "$build/deps"
cmake -S . -B "$build" -G 'Unix Makefiles' -DCMAKE_BUILD_TYPE=Release \
    -DBEATSLING_PLUGIN=ON -DCMAKE_OSX_ARCHITECTURES="$archs" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
    -DFETCHCONTENT_SOURCE_DIR_JUCE="$build/deps/JUCE-7.0.12"
cmake --build "$build" --config Release --parallel 3
artefacts="$build/BeatSling_artefacts/Release"
plugin="$artefacts/VST3/BeatSling.vst3"
for bundle in "$plugin" "$artefacts/Standalone/BeatSling.app"; do
    bin="$bundle/Contents/MacOS/BeatSling"
    [[ -x "$bin" ]] || fail "Missing product: $bin"
    if [[ "$arch" == universal ]]; then
        xcrun lipo "$bin" -verify_arch arm64 x86_64
    else
        xcrun lipo "$bin" -verify_arch "$host"
    fi
    codesign --force --sign - --timestamp=none "$bundle"
    codesign --verify --strict --verbose=2 "$bundle"
done
ctest --test-dir "$build" -C Release --output-on-failure --timeout 120
if command -v pluginval >/dev/null; then
    pluginval --strictness-level 5 --validate "$plugin"
else
    printf 'pluginval not found; host validation still required.\n'
fi
printf 'Built and checked locally: %s\n' "$plugin"
if [[ "$preview" == yes ]]; then
    platform=macos-arm64
    if [[ "$host" == x86_64 ]]; then platform=macos-x64; fi
    python3 -m unittest discover -s tests -p test_macos_packaging.py -v
    mkdir -p dist
    output="$(mktemp -d "$PWD/dist/local-$platform.XXXXXX")"
    runtime="$(mktemp -d "$build/runtime.XXXXXX")"
    python3 -m scripts.fetch_tools --platform "$platform" --output "$runtime/tools"
    zip="$(python3 -m scripts.package --platform "$platform" --plugin "$plugin" --tools "$runtime/tools" --output "$output")"
    python3 -m scripts.smoke_macos "$zip" --ui-test "$build/ui_tests"
    printf 'Private preview checked. Close your DAW, then run:\n'
    printf 'bash %q\n' "${zip%.zip}/Install.command"
fi
