#!/bin/bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
source ./mac-common.sh
export LC_ALL=C

release=2026.12.12
asset_url="https://github.com/yt-dlp/yt-dlp/releases/download/${release}/yt-dlp_macos"
asset_sha='1f5896e8d8f6a29c97ce1b9831923284cbe852d086a52b9d7286065e5bbed619'
asset_size=37929376
binary='BeatSling.vst3/Contents/MacOS/BeatSling'
[[ "$(/usr/bin/uname -m)" == arm64 && "$(cat ARCH)" == arm64 ]] ||
    fail 'This package is for Apple Silicon Macs (arm64).'
[[ -s SHA256SUMS && -f "$binary" && -f tools/manifest.json && ! -e tools/yt-dlp ]] ||
    fail 'Incomplete or unexpected package.'
for tool in ffmpeg qjs; do
    [[ -f "tools/$tool" ]] || fail "Missing tool: $tool."
done
[[ -z "$(find BeatSling.vst3 tools -type l -print)" ]] || fail 'Unexpected symbolic link inside the payload.'

list_checksums() {
    # Never open filenames from a receipt supplied by a package.
    find BeatSling.vst3 tools -type f ! -name .DS_Store -print | sort |
        while IFS= read -r path; do shasum -a 256 "$path"; done
}
list_checksums | cmp -s - SHA256SUMS ||
    fail 'The package has changed. Nothing was installed; use a fresh copy.'

printf '\nBeatSling · Apple Silicon\n'
printf 'The installer needs to download the official yt-dlp %s from GitHub (~38 MB).\n' "$release"
printf 'It verifies the downloaded file before installing. The download sends no beat links or project data.\n'
printf 'Download yt-dlp and install BeatSling? [y/N] '
if ! IFS= read -r answer; then answer=''; fi
case "$answer" in
    y|Y|yes|Yes|YES) ;;
    *) printf '\nCancelled. Nothing was installed.\n'; exit 0 ;;
esac

# No installation path changes until the explicit opt-in and verification pass.
download="$(mktemp -d "${TMPDIR:-/tmp}/beatsling-download.XXXXXX")"
cleanup_download() {
    if [[ -n "$download" ]]; then
        rm -f -- "$download/yt-dlp"
        rmdir -- "$download"
        download=''
    fi
}
trap cleanup_download EXIT
(
    # Also bound the output for curl versions that don't cap an unknown body length.
    ulimit -f 65536
    /usr/bin/curl --disable --fail --silent --show-error --location --max-redirs 4 \
      --connect-timeout 15 --max-time 150 --max-filesize "$asset_size" \
      --proto '=https' --proto-redir '=https' --output "$download/yt-dlp" "$asset_url"
) || fail 'GitHub download failed. Nothing was installed.'
actual_size="$(wc -c < "$download/yt-dlp" | tr -d '[:space:]')"
actual_sha="$(shasum -a 256 "$download/yt-dlp")"
[[ "$actual_size" == "$asset_size" && "${actual_sha%% *}" == "$asset_sha" ]] ||
    fail 'The downloaded yt-dlp did not match the pinned release. Nothing was installed.'
chmod +x "$download/yt-dlp"
/usr/bin/codesign --verify --strict "$download/yt-dlp" ||
    fail 'The downloaded yt-dlp signature did not verify. Nothing was installed.'

# Re-evaluate the install paths after the user prompt and network interval.
source ./mac-common.sh
mkdir -p "$vst" "$support"
stage="$(mktemp -d "$support/Install.XXXXXX")"
cleanup_prepared_stage() {
    cleanup_download
    if [[ -n "$stage" ]]; then rm -rf -- "$stage"; fi
}
trap cleanup_prepared_stage EXIT
/usr/bin/ditto BeatSling.vst3 "$stage/BeatSling.vst3"
/usr/bin/ditto tools "$stage/tools"
(
    cd -- "$stage"
    list_checksums | cmp -s - "$OLDPWD/SHA256SUMS" ||
        fail 'The staged package did not match. Nothing was installed.'
)
/usr/bin/ditto "$download/yt-dlp" "$stage/tools/yt-dlp"
(
    cd -- "$stage"
    staged_sha="$(shasum -a 256 tools/yt-dlp)"
    [[ "${staged_sha%% *}" == "$asset_sha" && -x tools/yt-dlp ]] ||
        fail 'The staged yt-dlp changed. Nothing was installed.'
    for path in BeatSling.vst3 tools/{yt-dlp,ffmpeg,qjs} tools/lib/*.dylib; do
        [[ -e "$path" ]] || continue
        /usr/bin/codesign --verify --strict "$path"
    done
    list_checksums > installed.sha256
)
cleanup_download
trap rollback EXIT
save_previous
mv "$stage/BeatSling.vst3" "$plugin"
mv "$stage/tools" "$tools"
mv "$stage/installed.sha256" "$receipt"
trap - EXIT
rmdir "$stage"
printf 'Installed: %s\nRestart your DAW and scan system VST3 folders.\n' "$plugin"
[[ -z "$backup" ]] || printf 'Previous installation: %s\n' "$backup"
