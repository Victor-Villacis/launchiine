#!/usr/bin/env bash
# Compile production code with in-memory Wii U services. No console or network required.
set -euo pipefail
cd "$(dirname "$0")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

for header in gui/sounds/SoundHandler.hpp sndcore2/core.h coreinit/{cache,dynload,mcp,memexpheap,memheap,thread,time,userconfig}.h \
    nn/{pdm,act}.h nn/acp/{nn_acp_types,title}.h malloc.h glm/glm.hpp gui/{GuiController,GuiElement,GuiImageData,GuiSound,sigslot}.h \
    common/common.h utils/{AsyncExecutor,TgaUtils,logger}.h fs/FSUtils.h \
    coreinit/title.h sysapp/{launch,switch,title}.h nn/ac.h nsysnet/nssl.h curl/curl.h; do
    mkdir -p "$tmp/$(dirname "$header")"
    touch "$tmp/$header"
done

if [[ "${1:-}" != covers ]]; then
    touch "$tmp/gd.h"
fi
flags=(-std=c++17 -O1 -g -pthread -fno-omit-frame-pointer -fno-sanitize-recover=all -I"$tmp" -I../src)
if [[ "$(uname)" == Darwin ]]; then
    flags+=(-nostdinc++ -isystem "$(xcrun --show-sdk-path)/usr/include/c++/v1")
fi
check=address,undefined
case "${1:-all}" in
    all) cases=(residents gallery plaza audio music accounts system_apps controllers dashboard player_tools player_actions search_input shelf_layout shelf_input quick_menu quick_actions quick_settings transitions runtime startup library desktop picker order menu theme launch boundary restore updates updates_worker gamedb catalog universal library_worker wishlist package_check emulators game_profiles emulator_actions) ;;
    threaded) cases=(residents audio threaded updates updates_worker catalog library_worker); check=thread ;;
    covers) cases=(covers theme_assets) ;;
    scaling)
        # Informational host timings, never a wall-clock gate for CI.
        for name in load_order picker matching stream cover_queue; do
            "${CXX:-c++}" "${flags[@]}" -O2 "${name}_benchmark.cpp" -o "$tmp/bench"
            "$tmp/bench"
        done
        exit 0
        ;;
    cache_benchmark)
        # Opt in to optimized timing. Keep instrumentation on in every correctness suite.
        "${CXX:-c++}" "${flags[@]}" -O2 -include platform.h cache_benchmark.cpp -o "$tmp/bench"
        "$tmp/bench"
        exit 0
        ;;
    residents|gallery|plaza|audio|music|accounts|system_apps|controllers|dashboard|player_tools|player_actions|search_input|shelf_layout|shelf_input|quick_menu|quick_actions|quick_settings|transitions|runtime|startup|library|desktop|picker|order|menu|theme|launch|boundary|restore|updates|updates_worker|gamedb|catalog|universal|library_worker|wishlist|package_check|emulators|game_profiles|emulator_actions) cases=("$1") ;;
    *) echo "Usage: $0 [all|threaded|residents|gallery|plaza|audio|music|accounts|system_apps|controllers|dashboard|player_tools|player_actions|search_input|shelf_layout|shelf_input|quick_menu|quick_actions|quick_settings|transitions|runtime|startup|library|desktop|picker|order|menu|theme|launch|boundary|restore|updates|updates_worker|gamedb|catalog|universal|library_worker|wishlist|package_check|emulators|game_profiles|emulator_actions|covers|scaling|cache_benchmark]" >&2; exit 2 ;;
esac
# The build job supplies both actual executables to player_tools. Check
# those exact artifacts against the original-menu preflight as well.
if [[ "${1:-}" == player_tools && $# == 3 ]]; then
    cases+=(restore)
fi
for test_name in "${cases[@]}"; do
    echo "Checking $test_name ($check)"
    case "$test_name" in
        startup|library|desktop|order|threaded) "${CXX:-c++}" "${flags[@]}" -include platform.h -fsanitize="$check" "$test_name.cpp" -o "$tmp/test" ;;
        boundary) "${CXX:-c++}" "${flags[@]}" -include boundary_platform.h -fsanitize="$check" boundary.cpp ../src/game/{GameList,TitleLauncher,WiiDisplay}.cpp -o "$tmp/test" ;;
        covers|theme_assets) "${CXX:-c++}" "${flags[@]}" -DUSE_SYSTEM_GD -fsanitize="$check" "$test_name.cpp" -lgd -lz -o "$tmp/test" ;;
        player_tools) "${CXX:-c++}" "${flags[@]}" -fsanitize="$check" player_tools.cpp -lz -o "$tmp/test" ;;
        universal|emulator_actions) "${CXX:-c++}" "${flags[@]}" -fsanitize="$check" "$test_name.cpp" ../src/game/OfflineLibrary.cpp -lz -o "$tmp/test" ;;
        residents|catalog|emulators|game_profiles|restore) "${CXX:-c++}" "${flags[@]}" -fsanitize="$check" "$test_name.cpp" -lz -o "$tmp/test" ;;
        *) "${CXX:-c++}" "${flags[@]}" -fsanitize="$check" "$test_name.cpp" -o "$tmp/test" ;;
    esac
    if [[ "$test_name" == player_tools ]]; then
        python3 -B stage_test_pair.py "$tmp" "${@:2}"
        (cd "$tmp" && ./test "$tmp")
    elif [[ "$test_name" == player_actions || "$test_name" == game_profiles || "$test_name" == emulator_actions ]]; then
        mkdir "$tmp/dialogs-$test_name"
        (cd "$tmp/dialogs-$test_name" && ../test)
    elif [[ "$test_name" == runtime ]]; then
        bash resources.sh
        "$tmp/test" "$tmp"
    else
        "$tmp/test" "${@:2}"
    fi
done
