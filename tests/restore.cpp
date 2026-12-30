// Exercise the helper marker protocol in memory and the launcher on a disposable filesystem.
#include "../helper_plugin/src/RestoreMenu.h"
#include "system/MenuFallback.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
    AromaPlugins::Status backend;
    std::string executable(bool plugin) {
        std::string image(1024, 0);
        image.replace(0, 9, "\x7f" "ELF\x01\x02\x01\xca\xfe");
        if (plugin) image.replace(9, 2, "PL");
        image.replace(16, 4, "\xfe\x01\x00\x14", 4);
        image[35] = 64; // Section table offset
        image[41] = 52;
        image[47] = 40;
        image[49] = 3;
        image[111] = 1; // PROGBITS
        image[115] = 4; // EXECINSTR
        image[122] = 1; // offset 256
        image[126] = 3; // length 768
        image[151] = 8; // NOBITS can extend beyond the file
        image[164] = 1;
        return image;
    }

    void diskChecks() {
        namespace fs = std::filesystem;
        using namespace MenuFallback;
        const auto old = fs::current_path();
        auto temporary = (fs::temp_directory_path() / "launchiine-restore-XXXXXX").string();
        assert(mkdtemp(temporary.data()));
        fs::current_path(temporary);
        auto put = [](const std::string &file, const std::string &data) {
            fs::create_directories(fs::path(file).parent_path());
            std::ofstream f(file, std::ios::binary);
            f << data;
            f.close();
            assert(f);
        };
        auto get = [](const std::string &file) {
            std::ifstream f(file, std::ios::binary);
            assert(f);
            return std::string(std::istreambuf_iterator<char>(f), {});
        };
        const std::string env = std::string(ROOT) + "aroma";
        const auto menu = env + "/men.rpx", off = menu + ".launchiine-off";
        const auto helper = env + "/plugins/launchiine_helper.wps";
        const auto valid = executable(false), wps = executable(true);
        const AromaPlugins::Plugin loaded{"launchiine helper", "v1.1", "vbarros22", ""};
        const AromaPlugins::Plugin other{"Another plugin", "", "", ""};
        auto blocked = [&] {
            const auto original = get(menu);
            assert(!prepare().empty());
            assert(get(menu) == original && !fs::exists(off) && !fs::exists(MARKER));
        };
        auto roundTrip = [&](const std::string &file) {
            const auto disabled = file + ".launchiine-off";
            assert(prepare().empty());
            assert(get(disabled) == valid && !fs::exists(file));
            const auto marker = get(MARKER);
            assert(matches(marker) && marker == disabled + "\n" + file + "\n");
            assert(!matches(marker.substr(0, marker.size()-1)));
            assert(!prepare().empty() && get(MARKER) == marker);
            auto inspect = [](const char *path) {
                return fs::is_regular_file(path) ? RestoreMenu::State::Regular : RestoreMenu::State::Missing;
            };
            assert(RestoreMenu::restore(marker, inspect, std::rename));
            assert(get(file) == valid && !fs::exists(disabled));
            assert(fs::remove(MARKER));
        };
        assert(!prepare().empty());
        put(menu, valid);
        blocked(); // Missing helper.
        put(helper, valid);
        blocked(); // An RPX renamed .wps is still not a plugin.
        put(helper, "incomplete");
        blocked();
        for (const auto field : {32, 40, 46, 48, 120, 124}) {
            auto damaged = wps;
            damaged[field] = char(0xff);
            put(helper, damaged);
            blocked();
        }
        auto noCode = wps;
        noCode[115] = 0;
        put(helper, noCode);
        blocked();
        put(helper, wps);
        put(menu, wps);
        blocked();
        put(menu, valid);
        backend = {0, false, {}};
        blocked(); // WUPS reported no active plugins.
        backend = {1, false, {other}};
        blocked(); // Helper file present but inactive.
        backend = {2, false, {loaded, loaded}};
        blocked();
        backend = {3, false, {loaded, loaded}};
        blocked(); // Two known helpers are unsafe even with one missing metadata record.
        backend = {1, true, {loaded}};
        blocked(); // Queued plugin reload.
        backend = {1, false, {loaded}};
        const auto extra = std::string(ROOT) + "alternate/men.rpx";
        put(extra, valid);
        blocked(); // Do not assume aroma was picked by the loader.
        assert(get(extra) == valid && fs::remove(extra));
        fs::create_symlink("men.rpx", extra);
        blocked(); // A stat error is not proof no other menu exists.
        fs::remove(extra);
        put(MARKER, "leave");
        assert(!prepare().empty() && get(MARKER) == "leave" && get(menu) == valid);
        fs::remove(MARKER);
        put(off, "leave");
        assert(!prepare().empty() && get(off) == "leave" && !fs::exists(MARKER) && get(menu) == valid);
        fs::remove(off);
        roundTrip(menu);
        backend = {};
        roundTrip(menu); // An unavailable WUPS API cannot establish absence.
        backend = {2, false, {other}};
        roundTrip(menu); // Partial metadata does not establish absence either.
        fs::rename(env, std::string(ROOT) + "custom");
        roundTrip(std::string(ROOT) + "custom/men.rpx");
        fs::current_path(old);
        fs::remove_all(temporary);
    }
}

AromaPlugins::Status AromaPlugins::status() { return backend; }

int main(int argc, char **argv) {
    if (argc == 3) {
        assert(LauncherUpdate::validFile(argv[1], false, nullptr, MenuFallback::sectionsFit));
        assert(LauncherUpdate::validFile(argv[2], true, nullptr, MenuFallback::sectionsFit));
        std::cout << "PASS executable sections for the built RPX and WPS\n";
    }
    diskChecks();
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
