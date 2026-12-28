#!/usr/bin/env bash
set -euo pipefail
generator="$(cd "$(dirname "$0")/.." && pwd)/filelist.sh"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir -p src/resources data/{images,sounds,fonts}
touch data/images/test.png data/sounds/test.ogg
bash "$generator"
header=src/resources/filelist.h
grep -q '"test.png"' "$header"
mv data/images/{test,new}.png
bash "$generator"
grep -q '"new.png"' "$header"
if grep -q '"test.png"' "$header"; then exit 1; fi
cp "$header" expected
touch data/fonts/New.png
if bash "$generator" 2>/dev/null; then exit 1; fi
cmp expected "$header"
echo "Manifest PASS (renames and collisions)"
