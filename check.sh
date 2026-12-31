#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
flags=(-std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all)
"${CC:-cc}" "${flags[@]}" -Ifirmware/calibration firmware/calibration/receiver.c tests/calibration.c -o "$tmp/calibration"
for script in web/*.js; do node --check "$script"; done
node tests/serial.cjs
node tests/calibration.cjs | "$tmp/calibration"
"${CC:-cc}" "${flags[@]}" -DHOST firmware/p25/stream.c -o "$tmp/p25"
python3 -B tests/p25.py "$tmp/p25"
python3 -B tests/adapter.py
"${CC:-cc}" "${flags[@]}" -Ifirmware/rf firmware/calibration/receiver.c firmware/rf/synth.c tests/synth.c -o "$tmp/synth"
"$tmp/synth"
python3 -B tests/release.py
