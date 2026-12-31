#!/usr/bin/env bash
# Run only on a trusted source archive created from the reviewed tag.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
for run in first second; do
  unzip -q dist/Aleonic-source.zip -d "$tmp/$run"
  (
    cd "$tmp/$run"
    test ! -e development
    test ! -e dist
    bash build-release.sh
    test -s dist/Aleonic.bin
    test -f dist/Aleonic.bin
    test ! -L dist/Aleonic.bin
  )
done
cmp "$tmp/first/dist/Aleonic.bin" "$tmp/second/dist/Aleonic.bin"
cp "$tmp/first/dist/Aleonic.bin" dist/Aleonic.bin
echo 'PASS identical firmware from two clean source archive extractions'
