// Exercise the helper plugin's real marker handling without accessing a disk.
#include "../helper_plugin/src/RestoreMenu.h"
#include <cassert>
#include <iostream>

int main() {
    using RestoreMenu::State;
    const std::string root     = "fs:/vol/external01/wiiu/environments/";
    const std::string original = root + "aroma/men.rpx";
    const std::string disabled = original + ".launchiine-off";
    auto marker                = [](const std::string &path) { return path + ".launchiine-off\n" + path + "\n"; };
    const std::string valid    = marker(original);
    int probes = 0, moves = 0;
    State from = State::Regular;
    State to   = State::Missing;
    int result = 0;
    auto inspect = [&](const char *path) {
        ++probes;
        assert(path == disabled || path == original);
        return path == disabled ? from : to;
    };
    auto moveFile = [&](const char *source, const char *dest) {
        ++moves;
        assert(source == disabled && dest == original);
        return result;
    };
    auto retireMarker = [&](const std::string &contents) { return RestoreMenu::restore(contents, inspect, moveFile); };

    for (const auto *bad : {"", ".", "..", ".hidden", "wrong/path", "one\\two", "usb:", "ab\rc", "name.", "name "}) {
        assert(!retireMarker(marker(root + bad + "/men.rpx")));
    }
    assert(!retireMarker(marker("fs:/vol/external01/wiiu/launchiine/men.rpx")));
    assert(!retireMarker(marker(root + "aroma/other.rpx")));
    assert(!retireMarker(marker(root + std::string("a\0b", 3) + "/men.rpx")));
    assert(!retireMarker(disabled + "\n" + root + "another/men.rpx\n"));
    assert(!retireMarker(valid.substr(0, valid.size() - 1)));
    assert(!retireMarker(valid + "another line\n"));
    assert(!retireMarker(""));
    assert(probes == 0 && moves == 0);

    // A failed rename keeps the marker so another application start can retry.
    result = -1;
    assert(!retireMarker(valid) && moves == 1);
    result = 0;
    assert(retireMarker(valid) && moves == 2);
    assert(retireMarker(disabled + "\r\n" + original + "\r\n") && moves == 3);

    to = State::Regular;
    assert(!retireMarker(valid)); // never replace an existing menu
    to = State::Unknown;
    assert(!retireMarker(valid)); // failed stat is not evidence the path is free
    to   = State::Missing;
    from = State::Unknown;
    assert(!retireMarker(valid));
    from = State::Missing;
    assert(!retireMarker(valid)); // neither file is visible yet
    to = State::Regular;
    assert(retireMarker(valid)); // already restored
    assert(moves == 3);
    std::cout << "Menu handoff and restore PASS\n";
}
