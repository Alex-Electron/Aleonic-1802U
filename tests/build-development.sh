#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp -R development/. "$work/"
node tests/development.cjs "$work"
(cd "$work" && bash compile.sh && cd installer/out && sha256sum -c SHA256SUMS)
