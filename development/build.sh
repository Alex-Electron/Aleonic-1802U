#!/usr/bin/env bash
# Build an owner-specific development package. No serial or network I/O.
set -euo pipefail
umask 077
if [[ $# != 1 ]]; then echo "Usage: bash development/build.sh /path/to/verified-backup.bin" >&2; exit 2; fi
backup=$(realpath "$1")
cd "$(dirname "$0")/.."
mkdir -p build
work=$(mktemp -d "$PWD/build/aleonic.XXXXXXXX")
trap 'echo "Private work directory: $work" >&2' EXIT
cp -R development/. "$work/"
node development/prepare.cjs "$backup" "$work"
(cd "$work" && bash compile.sh)
python3 -B development/package.py "$backup" "$work"
node development/verify.cjs "$backup" "$work"
echo "Verified development package: $work/Aleonic-0.18.7.bin"
echo "Local flasher: $work/web/index.html"
