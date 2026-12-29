#include "game/EmulatorLibrary.cpp"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace EmulatorLibrary;
using namespace std::string_literals;

namespace {
    using Fields         = std::array<std::string, 11>;
    const Fields example = {"000000001234ABCD", "nes", "Family/Café Tour (USA).NES", "Café Tour", "Horizon",
                            "Racing", "1998", "2", "Family", "FCE Ultra GX", "7"};

    std::string row(const Fields &entry) {
        auto line = entry.front();
        for (size_t i = 1; i < entry.size(); ++i) line += "\t" + entry[i];
        return line + "\n";
    }

    std::string file(const std::string &body, size_t count = 1) {
        char header[48];
        std::snprintf(header, sizeof(header), "LUE1\t%zu\t%08X\n", count,
                      unsigned(crc32(0, reinterpret_cast<const Bytef *>(body.data()), body.size())));
        return header + body;
    }

    void invalid() {
        Index index;
        auto source      = row(example);
        const auto valid = file(source);
        assert(index.parse(valid));
        for (size_t cut = 0; cut < valid.size(); ++cut) assert(!index.parse(valid.substr(0, cut)));
        for (const auto &bad : {file("", 0), file(source, 2), file(source, 10001), file(source, 0),
                                "LUE2" + valid.substr(4), "LUE1\t-1\t00000000\n"s, "LUE1\t1\tFFFFFFFF\n" + source,
                                file(source + source, 2), file(source + "\n"), file(source + "\t"), file("\xFF\n"),
                                file(source.substr(0, source.size() - 1)), file(std::string(2048, 'n') + "\n"),
                                std::string(Index::MAX_BYTES + 1, 'x')}) {
            assert(!index.parse(bad));
        }
        auto reject = [&](size_t i, const std::string &value) {
            auto fields = example;
            fields[i]   = value;
            assert(!index.parse(file(row(fields))));
        };
        for (auto key : {"", "0000000000000000", "0123456789abcdef", "0123456789ABCD", "0123456789ABCDEZ"}) reject(0, key);
        for (auto platform : {"", "NES", "../nes", "roms/nes", "snes", "wiiu", "install"}) reject(1, platform);
        for (auto path : {"", "/", "/x.nes", "../x.nes", "a/../x.nes", "a//x.nes", "a/b.nes/", "./x.nes", "x/.nes",
                          ".hidden/game.nes", "a\\b.nes", "a /b.nes", "a./b.nes", " a/b.nes", "a/.file.nes", "sd:/x.nes",
                          "mixed.NES ", "x?.nes", "x*.nes", "x|.nes", "x<.nes", "x\".nes", "x>.nes", ".nes", "x", "x.sfc",
                          "x.nes.rpx", "x.wuhb", "x.nes\ta", "x\r.nes", "x\n.nes", "\xC0\xAF.nes", "\xED\xA0\x80.nes"}) {
            reject(2, path);
        }
        reject(2, "x\0y.nes"s);
        reject(2, std::string(252, 'x') + ".nes");
        const auto longest = std::string(255, 'a') + "/" + std::string(250, 'b') + "/x.nes";
        assert(longest.size() == 512);
        reject(2, longest + "s");
        reject(2, "c/" + longest);
        auto fields = example;
        fields[2]   = longest;
        fields[10]  = "4294967295";
        assert(index.parse(file(row(fields))));
        assert(index.entries()[0].bytes == UINT32_MAX);
        for (auto b : {"", "0", "01", "-1", "+1", "7 ", "4294967296", "18446744073709551616"}) reject(10, b);
        for (auto name : {"", "\t", " start", "end ", "\x7f", "\r", "\n", "\xC2\x85", "\xF4\x90\x80\x80", "\xFF", "x\xCC"}) reject(3, name);
        reject(3, std::string(256, 'x'));
        for (auto i : {4, 5}) reject(i, std::string(129, 'x'));
        for (auto i : {8, 9}) reject(i, std::string(97, 'x'));
        for (auto year : {"0199", "123", "199A", "10000", "-001"}) reject(6, year);
        for (auto players : {"0", "01", "+1", "100", "2+"}) reject(7, players);
        for (auto app : {"fs:/vol/app", "../app", "x\\evil", "x\t", " RetroArch", "name."}) reject(9, app);
        fields    = example;
        fields[2] = "different.nes";
        assert(!index.parse(file(source + row(fields), 2))); // duplicate key
        fields[0] = "0000000000000002";
        fields[2] = "family/Café TOUR (USA).nes";
        assert(!index.parse(file(source + row(fields), 2))); // alias on a case-insensitive volume
        auto middle = example;
        middle[0]   = "AAAAAAAAAAAAAAAA";
        middle[2]   = "Other.nes";
        assert(!index.parse(file(source + row(middle) + row(fields), 3)));
        fields[0] = example[0];
        fields[2] = "Third.nes";
        assert(!index.parse(file(source + row(middle) + row(fields), 3)));
        // The last good snapshot survives all failed replacements.
        assert(index.entries().size() == 1 && index.entries()[0].path == longest);
    }

    void filters() {
        const Fields next  = {"0000000000000002", "snes", "A.smc", "Café Tour 2", "", "", "", "", "Racers", "", "1"};
        const Fields third = {"0000000000000003", "gb", "A.gb", "宇宙", "Café Tour", "Puzzle", "", "", "Family", "Old Name", "10"};
        Index index;
        assert(index.parse(file(row(next) + row(third) + row(example), 3)));
        using Hits = std::vector<size_t>;
        assert(index.search("") == Hits({0, 1, 2}));
        assert(index.search("cafe tour") == Hits({2, 0, 1}));
        assert(index.search("CT2") == Hits{0});
        assert(index.search("@nes cafe") == Hits{2});
        assert(index.search("Racing 1998") == Hits{2});
        assert(index.search("tour horizon") == Hits{2});
        assert(index.search("USA") == Hits{2});
        assert(index.search("宇宙") == Hits{1});
        assert(index.search("000000001234abcd") == Hits{2});
        assert(index.search("", "", "Family") == Hits({1, 2}));
        assert(index.search("tour", "gb", "Family") == Hits{1});
        assert(index.search("", "snes", "Family").empty());
        assert(index.search("", "ps2").empty());
        assert(index.search(std::string(257, 'x')).empty());
        assert(index.entries()[2].players == "2" && index.entries()[2].year == "1998");
        assert(contentPath(index.entries()[2]) == "sd:/roms/nes/Family/Café Tour (USA).NES");
    }

    void installedGames() {
        assert(virtualPlatform("WUP-P-FABE/0001") == "nes");
        assert(virtualPlatform("WUP-P-JABC") == "snes");
        assert(virtualPlatform("WUP-P-NABC") == "n64");
        assert(virtualPlatform("WUP-P-DABC") == "nds");
        assert(virtualPlatform("WUP-P-PABC") == "gba");
        assert(virtualPlatform("WUP-P-PDBC/0001") == "gba");
        assert(virtualPlatform("WUP-P-PNAB") == "pce");
        assert(virtualPlatform("WUP-P-PPAB") == "pce");
        assert(virtualPlatform("WUP-N-FABC") == "nes");
        assert(virtualPlatform("WUP-N-JABC/0001") == "snes");
        assert(virtualPlatform("WUP-N-NABC") == "n64");
        assert(virtualPlatform("WUP-N-DABC") == "nds");
        assert(virtualPlatform("WUP-N-PAAB") == "gba");
        assert(virtualPlatform("WUP-N-PNAB") == "pce");
        for (auto code : {"", "WUP-P-N", "WUP-P-VABC", "WUP-P-PEAB", "WUP-P-AABC", "WUP-N-HABC", "WUP-Q-FABC"}) {
            assert(virtualPlatform(code).empty());
        }

        constexpr uint64_t id = 0x000500001234ABCDULL;
        Entry live{"untrusted", "snes", "ignored.smc", "Solar\nDash", "Orbit", "Racing", "1993", "2", "USB", "RetroArch", 17, id};
        Entry another;
        another.liveId   = 0x00050002F0000001ULL;
        another.platform = "gba";
        another.title    = "Console demo";
        Index index;
        assert(!index.parse("corrupt"));
        for (uint64_t bad : {0ULL, 0x0005000E1234ABCDULL, 0x0005000C1234ABCDULL, 0x0005000F1234ABCDULL, 0x000500101234ABCDULL}) {
            auto invalid   = live;
            invalid.liveId = bad;
            index.bindInstalled({invalid});
            assert(index.entries().empty());
        }
        auto absent = live;
        absent.title.clear();
        auto unknown     = live;
        unknown.platform = "wiiu";
        index.bindInstalled({absent, unknown, live, live, another});
        assert(index.entries().size() == 2);
        const auto &first = index.entries()[0];
        assert(first.liveId == id && first.key == "000500001234ABCD" && first.title == "Solar Dash");
        assert(first.path.empty() && first.preferred.empty() && !first.bytes && first.collection == "USB");
        assert(!available(first) && contentPath(first).empty() && contentPath(live).empty());
        using Hits = std::vector<size_t>;
        assert(index.search("00050000-1234ABCD") == Hits{0});
        assert(index.search("solar dash", "snes", "USB") == Hits{0});
        assert(index.search("@gba demo") == Hits{1});
        index.bindInstalled({another});
        assert(index.entries().size() == 1 && index.entries()[0].liveId == another.liveId);
        assert(index.search("solar").empty() && index.search("demo") == Hits{0});
        auto disk = example;
        disk[0]   = titleIdText(id);
        assert(index.parse(file(row(disk))));
        index.bindInstalled({live});
        assert(index.entries().size() == 2);
        assert(index.entries()[0].key == index.entries()[1].key);
        assert(index.entries()[0].liveId == 0 && index.entries()[1].liveId == id);
        assert(index.entries()[0].path == disk[2] && !contentPath(index.entries()[0]).empty());
        assert(!index.parse("bad replacement") && index.entries().size() == 2);
        index.bindInstalled({});
        assert(index.entries().size() == 1 && index.entries()[0].path == disk[2]);
        assert(index.search("solar").empty() && index.search("cafe") == Hits{0});
    }

    void adapters() {
        constexpr uint64_t app      = 0x0005000F00000001ULL;
        const std::vector<App> live = {{app, "RetroArch"}, {app + 1, "FCE Ultra GX"}, {app + 2, "mGBA"}, {app + 3, "NooDS"}, {app + 4, "Our64"}, {app + 5, "WiiUStation"}, {app + 6, "RetroArch Helper"}, {app + 7, "Fake RetroArch"}, {0x0005000011111111ULL, "RetroArch"}, {app + 8, "RetroArch\0evil"s}, {app, "retroarch"}, {app + 9, "RetroArch"}, {app + 9, "Other"}};
        auto check                  = [&](const std::string &platform, std::vector<unsigned> expected) {
            const auto result = compatible(platform, live);
            assert(result.size() == expected.size());
            for (size_t i = 0; i < expected.size(); ++i) assert(result[i].id == app + expected[i]);
        };
        check("nes", {0, 1});
        check("gb", {0, 2});
        check("gbc", {0, 2});
        check("gba", {0, 2, 3});
        check("n64", {4});
        check("nds", {3});
        check("psx", {0, 5});
        check("other", {});
        assert(compatible("nes", {}).empty());
        assert(label("unknown").empty());
        Index index;
        for (const auto &platform : platforms) {
            assert(!label(std::string(platform.id)).empty());
            for (const auto ext : platform.extensions) {
                if (ext.empty()) continue;
                auto fields = example;
                fields[1]   = platform.id;
                fields[2]   = "Game." + std::string(ext);
                fields[9].clear();
                assert(index.parse(file(row(fields))));
            }
            for (const auto name : platform.apps) {
                if (name.empty()) continue;
                assert(compatible(std::string(platform.id), {{app, std::string(name)}}).size() == 1);
            }
        }
    }

    void scanNativeFolders() {
        namespace fs = std::filesystem;
        assert(nativeFolder("nes") == "sd:/fceugx/roms/");
        assert(nativeFolder("snes") == "sd:/snes9xgx/roms/");
        for (auto id : {"gb", "gbc", "gba"}) assert(nativeFolder(id) == "sd:/vbagx/roms/");
        assert(nativeFolder("genesis") == "sd:/wiiu/apps/genplusultimate/roms/");
        assert(nativeFolder("n64").empty() && nativeFolder("../nes").empty());
        const fs::path sd = "fs:/vol/external01";
        auto put          = [&](const fs::path &relative) {
            const auto path = sd / relative;
            fs::create_directories(path.parent_path());
            std::ofstream(path, std::ios::binary) << "fixture";
        };
        Index index;
        assert(index.scanNative() == Scan::Ready && index.entries().empty());
        assert(index.parse(file(row(example))));
        const auto imported = contentPath(index.entries().front());
        const auto nes      = sd / "fceugx/roms";
        put("fceugx/roms/Alpha.NES");
        put("fceugx/roms/Family/Beta.fds");
        put("snes9xgx/roms/Super.sMc");
        put("snes9xgx/roms/Other.SFC");
        put("vbagx/roms/Green.gb");
        put("vbagx/roms/gbc/Color.GBC");
        put("vbagx/roms/gba/Advance.GBA");
        for (auto ext : {"md", "GEN", "smd"}) put("wiiu/apps/genplusultimate/roms/Drive."s + ext);
        put("wiiu/apps/genplusultimate/roms/Unknown.bin");
        for (auto name : {".hidden.nes", "._Alpha.NES", ".hidden/game.nes", " Bad.nes", "bad?.nes", "wrong.sfc",
                          "Family/Nested/Deep.nes", "Unsupported.zip", "Fake.nes.wuhb"}) {
            put("fceugx/roms/"s + name);
        }
        std::ofstream(nes / "Empty.nes");
        fs::create_symlink(fs::absolute(nes / "Alpha.NES"), nes / "Alias.nes");
        fs::create_directory_symlink(fs::absolute(nes / "Family"), nes / "Alias");
        assert(index.scanNative() == Scan::Ready);
        const auto &rows = index.entries();
        assert(rows.size() == 11 && contentPath(rows[0]) == imported && !rows[0].native);
        assert(rows[1].title == "Advance" && rows[2].title == "Alpha");
        std::set<std::string> keys;
        for (size_t i = 1; i < rows.size(); ++i) {
            const auto &e = rows[i];
            assert(e.native && !e.liveId && e.bytes == 7 && e.collection == "SD");
            assert(hex(e.key, 16) && keys.insert(e.key).second && e.key != example[0]);
            assert(contentPath(e) == nativeFolder(e.platform) + e.path && available(e));
            if (i > 1) assert(rows[i - 1].title <= e.title);
        }
        assert(index.search("Drive", "genesis").size() == 3);
        assert(index.search("", "snes", "SD").size() == 2);
        for (auto id : {"gb", "gbc", "gba"}) assert(index.search("", id).size() == 1);
        const auto alpha = rows[2];
        assert(contentPath(alpha) == "sd:/fceugx/roms/Alpha.NES");
        assert(contentPath(rows[index.search("Beta").at(0)]) == "sd:/fceugx/roms/Family/Beta.fds");
        auto bad = alpha;
        bad.path = "a/b/c.nes";
        assert(contentPath(bad).empty() && !available(bad));
        bad.path = "../Alpha.NES";
        assert(contentPath(bad).empty() && !available(bad));
        auto collision = example;
        collision[0]   = alpha.key;
        Index conflict;
        assert(conflict.parse(file(row(collision))));
        assert(conflict.scanNative() == Scan::Error && conflict.entries().size() == 1);
        assert(contentPath(conflict.entries().front()) == imported);

        Entry live;
        live.liveId   = 0x000500001234ABCDULL;
        live.platform = "nes";
        live.title    = "Installed";
        index.bindInstalled({live});
        assert(index.scanNative() == Scan::Ready && rows.size() == 12 && rows[2].key == alpha.key);
        assert(rows.back().liveId == live.liveId && index.search("Installed").at(0) == 11);
        fs::remove(nes / "Family/Beta.fds");
        fs::rename(sd / "vbagx/roms", sd / "vbagx/old");
        put("vbagx/roms"); // A regular file blocks the root after two readable systems.
        assert(index.scanNative() == Scan::Error && rows.size() == 12 && !index.search("Beta").empty());
        fs::remove(sd / "vbagx/roms");
        fs::create_directory_symlink(fs::absolute(sd / "vbagx/old"), sd / "vbagx/roms");
        assert(index.scanNative() == Scan::Ready && rows.size() == 8);
        assert(index.search("Beta").empty() && index.search("", "gba").empty());
        assert(rows.back().liveId == live.liveId && index.search("Installed").at(0) == 7);
        assert(rows[index.search("Alpha").at(0)].key == alpha.key);
        std::ofstream(nes / "Alpha.NES", std::ios::app) << "changed";
        assert(!available(alpha));
        fs::rename(sd / "fceugx", sd / "old");
        fs::create_directory_symlink(fs::absolute(sd / "old"), sd / "fceugx");
        assert(index.scanNative() == Scan::Ready && index.search("Alpha").empty());
        fs::remove_all(sd);
        std::atomic<bool> cancel{true};
        const auto prior = rows.size();
        assert(index.scanNative(&cancel) == Scan::Cancelled && rows.size() == prior && rows.back().liveId == live.liveId);
        cancel = false;
        assert(index.scanNative(&cancel) == Scan::Ready && rows.size() == 2 && rows.back().liveId == live.liveId);
        assert(isRetroArch({0, "rETroaRCh"}) && !isRetroArch({0, "RetroArch Plus"}));
        index.bindInstalled({});
        assert(rows.size() == 1 && contentPath(rows.front()) == imported);

        for (size_t i = 0; i < Index::MAX_FOLDERS + 1; ++i) fs::create_directories(nes / std::to_string(i));
        assert(index.scanNative() == Scan::Limit && rows.size() == 1);
        fs::remove_all(nes);
        fs::create_directories(nes);
        for (size_t i = 0; i < Index::MAX_NATIVE; ++i) std::ofstream(nes / (std::to_string(i) + ".nes")) << "x";
        assert(index.scanNative() == Scan::Ready && rows.size() == Index::MAX_NATIVE + 1);
        put("fceugx/roms/Extra.nes");
        assert(index.scanNative() == Scan::Limit && rows.size() == Index::MAX_NATIVE + 1 && index.search("Extra").empty());
        fs::remove_all(sd);
    }

    void preflight() {
        namespace fs     = std::filesystem;
        const auto cwd   = fs::current_path();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto temp  = fs::temp_directory_path() / ("launchiine-emulators-" + std::to_string(stamp));
        assert(fs::create_directory(temp));
        fs::current_path(temp);
        Index index;
        assert(index.parse(file(row(example))));
        auto entry          = index.entries().front();
        const fs::path root = "fs:/vol/external01/roms/nes";
        const auto path     = root / entry.path;
        assert(!available(entry));
        fs::create_directories(path);
        assert(!available(entry));
        fs::remove(path);
        std::ofstream(path, std::ios::binary) << "fixture";
        assert(available(entry));
        entry.bytes = 0;
        assert(!available(entry));
        entry.bytes = 8;
        assert(!available(entry));
        entry.bytes    = 7;
        entry.platform = "nes/..";
        assert(contentPath(entry).empty() && !available(entry));
        entry.platform = "nes";
        entry.path     = "../nes/" + example[2];
        assert(contentPath(entry).empty() && !available(entry));
        fs::create_symlink(fs::absolute(path), root / "Alias.nes");
        entry.path = "Alias.nes";
        assert(!available(entry));
        fs::create_directory_symlink(fs::absolute(path.parent_path()), root / "Link");
        entry.path = "Link/" + path.filename().string();
        assert(!available(entry));
        fs::remove(path);
        entry.path = example[2];
        assert(!available(entry));
        scanNativeFolders();
        fs::current_path(cwd);
        fs::remove_all(temp);
    }

    void scale() {
        std::string body;
        for (size_t i = 1; i <= Index::MAX_ENTRIES; ++i) {
            const auto number = std::to_string(i);
            auto fields       = example;
            fields[0]         = std::string(16 - number.size(), '0') + number;
            fields[2]         = number + ".nes";
            fields[3]         = "Trial " + number;
            body += row(fields);
        }
        using Clock = std::chrono::steady_clock;
        auto micros = [](auto elapsed) { return std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count(); };
        auto data   = file(body, Index::MAX_ENTRIES);
        Index index;
        const auto start = Clock::now();
        assert(index.parse(std::move(data)));
        const auto parsed = Clock::now();
        assert(index.search("", "nes", "Family").size() == Index::MAX_ENTRIES);
        assert(index.search("trial 10").front() == 9);
        assert(index.search("trial 10000") == std::vector<size_t>{9999});
        assert(index.search("missing").empty());
        std::cout << "10000 synthetic entries, parse " << micros(parsed - start) << " us, four queries " << micros(Clock::now() - parsed) << " us\n";
    }
} // namespace

int main(int argc, char **argv) {
    invalid();
    filters();
    installedGames();
    adapters();
    preflight();
    scale();
    if (argc == 2) {
        std::ifstream stream(argv[1], std::ios::binary);
        assert(stream);
        Index index;
        assert(index.parse(std::string(std::istreambuf_iterator<char>(stream), {})));
        std::cout << "Builder replay PASS for " << index.entries().size() << " entries\n";
    }
    std::cout << "Emulator library PASS for import, native scans, filtering, adapter allowlist and content preflight\n";
}
