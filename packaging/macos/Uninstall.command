#!/bin/bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
source ./mac-common.sh
[[ "$existing" == 1 ]] || { printf 'No user installation found.\n'; exit 0; }
trap rollback EXIT
save_previous
trap - EXIT
printf 'Removed from VST3. Your downloaded audio was not touched.\n'
printf 'Recoverable copy (delete in Finder when ready): %s\n' "$backup"
