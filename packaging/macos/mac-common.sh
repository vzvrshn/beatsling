# Sourced by the two macOS actions. No sudo, no writes to the DAW or Documents.
fail() { printf '%s\n' "$*" >&2; exit 1; }
[[ "$(uname -s)" == Darwin ]] || fail 'This package is for macOS.'
[[ "$HOME" == /* && "$HOME" != / ]] || fail 'Invalid home directory.'
umask 077
support="$HOME/Library/Application Support/BeatSling"
vst="$HOME/Library/Audio/Plug-Ins/VST3"
plugin="$vst/BeatSling.vst3"
tools="$support/tools"
receipt="$support/installed.sha256"

# Never merge a new payload with a symlink, legacy install or unrelated folder.
for path in "$HOME/Library" "$HOME/Library/Audio" "$HOME/Library/Audio/Plug-Ins" \
            "$vst" "$plugin" "$HOME/Library/Application Support" "$support" "$tools" "$receipt"; do
    [[ ! -L "$path" ]] || fail "Refusing linked path: $path"
done
existing=0
if [[ -e "$plugin" || -e "$tools" || -e "$receipt" ]]; then
    [[ -d "$plugin" && -d "$tools" && -s "$receipt" && -f "$receipt" ]] ||
        fail 'Found an incomplete or unmanaged BeatSling installation. Nothing was changed.'
    [[ -f "$plugin/Contents/MacOS/BeatSling" && -f "$tools/manifest.json" ]] ||
        fail 'Existing folders are not a BeatSling installation.'
    existing=1
fi

# Retain a recoverable copy outside the host scan path. If any move fails,
# restore only the original items that were moved successfully.
backup=''
stage=''
rollback() {
    local rc=$?
    trap - EXIT
    set +e
    if [[ -n "$stage" ]]; then
        [[ -e "$stage/BeatSling.vst3" || ! -d "$plugin" ]] || mv "$plugin" "$stage/BeatSling.vst3"
        [[ -e "$stage/tools" || ! -d "$tools" ]] || mv "$tools" "$stage/tools"
        [[ -e "$stage/installed.sha256" || ! -f "$receipt" ]] || mv "$receipt" "$stage/installed.sha256"
    fi
    if [[ -n "$backup" ]]; then
        [[ ! -d "$backup/BeatSling.vst3" || -e "$plugin" ]] || mv "$backup/BeatSling.vst3" "$plugin"
        [[ ! -d "$backup/tools" || -e "$tools" ]] || mv "$backup/tools" "$tools"
        [[ ! -f "$backup/installed.sha256" || -e "$receipt" ]] || mv "$backup/installed.sha256" "$receipt"
        printf 'Check the recovery folder if needed: %s\n' "$backup" >&2
    fi
    exit "$rc"
}
save_previous() {
    if [[ "$existing" == 1 ]]; then
        backup="$(mktemp -d "$support/Previous.XXXXXX")"
        mv "$plugin" "$backup/BeatSling.vst3"
        mv "$tools" "$backup/tools"
        mv "$receipt" "$backup/installed.sha256"
    fi
}
