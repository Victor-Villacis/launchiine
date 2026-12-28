#!/usr/bin/env bash
set -euo pipefail
generator="$(cd "$(dirname "$0")/.." && pwd)/filelist.sh"
assets="$(dirname "$generator")/data/fonts"
# The bundled Regular face and its OFL must travel together.
python3 -B - "$assets" <<'CHECK'
import hashlib
from pathlib import Path
import sys
assets = Path(sys.argv[1])
font = (assets / "atkinson.ttf").read_bytes()
notice = (assets / "atkinson_OFL.txt").read_text()
assert hashlib.sha256(font).hexdigest() == "7fb917c89019896d0b52ee84b7cbb3304c18cb90b19a62f5e32712bd23e97669"
assert "Copyright 2020 Braille Institute of America, Inc." in notice
assert "SIL OPEN FONT LICENSE Version 1.1" in notice
CHECK
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir -p src/resources data/{images,sounds,fonts}
touch data/images/test.png data/sounds/test.ogg
cp "$assets"/atkinson* data/fonts/
bash "$generator"
header=src/resources/filelist.h
grep -q '"test.png"' "$header"
grep -q '"atkinson.ttf"' "$header"
grep -q '"atkinson_OFL.txt"' "$header"
mv data/images/{test,new}.png
bash "$generator"
grep -q '"new.png"' "$header"
if grep -q '"test.png"' "$header"; then exit 1; fi
cp "$header" expected
touch data/fonts/New.png
if bash "$generator" 2>/dev/null; then exit 1; fi
cmp expected "$header"
echo "Manifest PASS (renames and collisions)"
