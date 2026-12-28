#include "game/PackageCheck.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

int main() {
    namespace fs = std::filesystem;
    using namespace PackageCheck;
    // The Wii U device prefix is an ordinary relative directory on the host.
    const auto original = fs::current_path();
    const auto stamp    = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto pattern  = fs::temp_directory_path() / ("launchiine-package-" + std::to_string(stamp));
    assert(fs::create_directory(pattern));
    fs::current_path(pattern);
    const fs::path base       = "fs:/vol/external01/install";
    const std::string name    = "Example! (USA) [00050000FA000001]";
    const auto file           = base / name / "title.tmd";
    constexpr uint64_t game   = 0x00050000FA000001ULL;
    constexpr uint64_t update = 0x0005000EFA000001ULL;
    assert(check(name, game) == State::Missing);
    fs::create_directories(file.parent_path());
    assert(check(name, game) == State::Missing);

    auto write = [&](uint64_t id, size_t length) {
        std::vector<uint8_t> data(0x18c + 8, 0);
        for (size_t i = 0; i < 8; ++i) data[0x18c + i] = id >> (56 - 8 * i);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char *>(data.data()), length);
        assert(out.good());
    };
    write(game, 0);
    assert(check(name, game) == State::Unreadable);
    write(game, 0x18c + 7);
    assert(check(name, game) == State::Unreadable);
    write(0, 0x18c + 8);
    assert(check(name, game) == State::Unreadable);
    write(game, 0x18c + 8);
    assert(check(name, game) == State::Present);
    assert(check(name, update) == State::Different);
    assert(check(name, 0) == State::Unreadable);
    write(update, 0x18c + 8);
    assert(check(name, update) == State::Present);
    assert(check(name, game) == State::Different);

    for (const auto *bad : {"", ".", "..", ".hidden", "trailing.", "space ", "foo\nbar", "../other",
                            "abs:/", "device:foo", "/absolute", "a/b", "a\\b", "a?b", "x|y", "a*",
                            "x<y", "x>y", "a\"b", "\x7f"}) {
        assert(check(bad, game) == State::Unreadable);
    }
    assert(check(name + '\0' + "ignored", update) == State::Unreadable);
    assert(check(std::string(256, 'a'), game) == State::Unreadable);
    const auto longest = std::string(255, 'x');
    fs::rename(file.parent_path(), base / longest);
    assert(check(longest, update) == State::Present);
    fs::current_path(original);
    fs::remove_all(pattern);
    puts("Package metadata PASS for exact ID, updates, missing and short files, unsafe paths and 255-byte names");
}
