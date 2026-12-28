#!/usr/bin/env bash
# Smoke-test the exact optional files staged for both CI and tagged releases.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ $# != 1 || "$1" != /* ]]; then
    echo 'Usage: bash tests/ship_plaza.sh /absolute/path/to/new-staging-directory' >&2
    exit 2
fi
node tests/test_plaza_studio.mjs
node tests/test_world_pack.mjs
node tests/test_compact_pack.mjs
node tools/themes/package-plaza.mjs "$1"
if command -v sha256sum >/dev/null; then
    (cd "$1" && sha256sum -c SHA256SUMS)
else
    (cd "$1" && shasum -a 256 -c SHA256SUMS)
fi
CXX="${CXX:-clang++}" tests/run.sh residents "$1"/packs/*/residents.lpr
