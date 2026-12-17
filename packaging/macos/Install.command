#!/bin/bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
source ./mac-common.sh
[[ "$(cat ARCH)" == "$(uname -m)" ]] || fail 'Wrong architecture. Use a package built for this Mac.'
[[ -s SHA256SUMS && -f BeatSling.vst3/Contents/MacOS/BeatSling && -f tools/manifest.json ]] ||
    fail 'Incomplete package.'
for tool in yt-dlp ffmpeg qjs; do
    [[ -f "tools/$tool" ]] || fail "Missing tool: $tool"
done
links="$(find BeatSling.vst3 tools -type l -print)"
[[ -z "$links" ]] || fail 'Unexpected symbolic link inside the payload.'
verify_files() {
    # Generate the list ourselves; never open paths supplied by a checksum file.
    find BeatSling.vst3 tools -type f ! -name .DS_Store -print | LC_ALL=C sort |
        while IFS= read -r path; do shasum -a 256 "$path"; done | cmp -s - "$1"
}
verify_files SHA256SUMS || fail 'The package has changed. Use a fresh copy.'
mkdir -p "$vst" "$support"
stage="$(mktemp -d "$support/Install.XXXXXX")"
ditto BeatSling.vst3 "$stage/BeatSling.vst3"
ditto tools "$stage/tools"
cp SHA256SUMS "$stage/installed.sha256"
(
    cd "$stage"
    verify_files installed.sha256 || fail 'Staged copy did not match the archive.'
    chmod +x BeatSling.vst3/Contents/MacOS/BeatSling tools/{yt-dlp,ffmpeg,qjs}
    for path in BeatSling.vst3 tools/{yt-dlp,ffmpeg,qjs} tools/lib/*.dylib; do
        [[ -e "$path" ]] || continue
        codesign --verify --strict "$path"
    done
)
trap rollback EXIT
save_previous
mv "$stage/BeatSling.vst3" "$plugin"
mv "$stage/tools" "$tools"
mv "$stage/installed.sha256" "$receipt"
trap - EXIT
rmdir "$stage"
printf 'Installed: %s\nRestart your DAW and scan system VST3 folders.\n' "$plugin"
[[ -z "$backup" ]] || printf 'Previous installation: %s\n' "$backup"
