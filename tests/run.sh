#!/usr/bin/env bash
# Compile the real GameList implementation against an in-memory Wii U API.
set -euo pipefail
cd "$(dirname "$0")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# Keep the fake SDK out of the production include path. platform.h provides
# definitions for these headers in both tests.
for header in coreinit/{cache,mcp,memexpheap,memheap,thread,time,userconfig}.h \
    nn/acp/{nn_acp_types,title}.h malloc.h gui/{GuiImageData,sigslot}.h \
    common/common.h utils/{AsyncExecutor,TgaUtils,logger}.h fs/FSUtils.h; do
    mkdir -p "$tmp/$(dirname "$header")"
    touch "$tmp/$header"
done

flags=(-std=c++17 -O1 -g -pthread -fno-omit-frame-pointer -fno-sanitize-recover=all -I"$tmp" -I../src -include platform.h)
if [[ "$(uname)" == Darwin ]]; then
    flags+=(-nostdinc++ -isystem "$(xcrun --show-sdk-path)/usr/include/c++/v1")
fi
case "${1:-startup}" in
    startup) test_name=startup; check=address,undefined ;;
    threaded) test_name=threaded; check=thread ;;
    *) echo "Usage: $0 [startup|threaded]" >&2; exit 2 ;;
esac
"${CXX:-c++}" "${flags[@]}" -fsanitize="$check" "$test_name.cpp" -o "$tmp/test"
"$tmp/test"
