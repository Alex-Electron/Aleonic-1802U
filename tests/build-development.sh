#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp -R development/. "$work/"
node tests/development.cjs "$work"
(cd "$work" && bash compile.sh && cd installer/out && sha256sum -c SHA256SUMS)
PYTHONPATH="$work/installer/tools" python3 -B - <<'PY'
from symbols import address
assert address('ffffffff81c08000') == address('81c08000') == 0x81c08000
assert address('ffffffff82140000') == 0x82140000
for invalid in ('ffffffff00000000', '0000000181c08000', '-1'):
    try:
        address(invalid)
    except ValueError:
        continue
    raise AssertionError(invalid)
PY
