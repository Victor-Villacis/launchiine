#include "game/GameSources.h"
#include "game/OfflineLibrary.h"
#include <algorithm>
#include <cstdio>
#include <zlib.h>
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace OfflineLibrary;
using namespace std::string_literals;

namespace {
    const std::string base =
            "U:ASDE01\t0005000010000001\tASDE01\tSolar Dash 8\tWii U\tNTSC-U\t2014\t4\tracing, adventure\tPlanet Labs\tSun Racer|Pilot’s Cup\tWiiU\tSolar Dash [0005000010000001]\tsolar dash 8|sun racer|pilot s cup\n";
    const std::string edition =
            "U:ASDP01\t\tASDP01\tSun Racer\tWii U\tPAL\t2015\t2\tracing\tPlanet Labs Europe\tSolar Dash 8\tWiiU\t\tsun racer|solar dash 8\n";
    const std::string addon =
            "T:0005000E10000001\t0005000E10000001\t\tSolar Dash Patch\tWii U\tUSA\t\t\tSoftware update\tPlanet Labs\tASDE\tUpdate\tSolar Patch (UPDATE)\tsolar dash patch|asde\n";
    const std::string other =
            "W:ASDE01\t\tASDE01\tSkies\tGameCube\tJapan\t2003\t1\tarcade\tSky Studio\t空\tGameCube\t\tskies|空\n";
    const std::string classic =
            "U:FBCE\t\tFBCE\tCafé Stars\tNES\tUSA\t2011\t1\trpg\tBright\t\tVC-NES\t\tcafe stars\n";

    std::string file(const std::string &body, unsigned count, unsigned installers) {
        char header[64];
        std::snprintf(header, sizeof(header), "LUI1\t%u\t%u\t%08X\n", count, installers,
                      unsigned(crc32(0, reinterpret_cast<const Bytef *>(body.data()), body.size())));
        return header + body;
    }

    std::string change(std::string value, const std::string &before, const std::string &after) {
        const auto pos = value.find(before);
        assert(pos != std::string::npos);
        return value.replace(pos, before.size(), after);
    }

    void invalid() {
        Index index;
        const auto valid = file(base, 1, 1);
        assert(index.parse(valid));
        for (size_t cut = 0; cut < valid.size(); ++cut) assert(!index.parse(valid.substr(0, cut)));
        for (const auto &bad : {change(valid, "LUI1", "LUI2"), change(valid, "Solar", "polar"), file(base, 1, 0),
                                file("", 0, 0), file(base, 0, 0), file(base, 24001, 1), file(base, 1, 2), file(base + base, 2, 2),
                                file(base + change(base, "U:ASDE01\t", "T:0005000010000001\t"), 2, 2),
                                file(base + "\n", 1, 1), file(base + std::string(8192, 'x') + "\n", 2, 1),
                                std::string(Index::MAX_BYTES + 1, 'X')}) {
            assert(!index.parse(bad));
        }
        for (const auto &bad : {"../outside", ".hidden", "trailing.", "trailing ", "bad*", "a/b", "..", ".", "fs:bad", "a\\b", "\r", "\x7f", "\xC0\xAF", "\xC2", "\xED\xA0\x80", "\xF4\x90\x80\x80"}) {
            assert(!index.parse(file(change(base, "Solar Dash [0005000010000001]", bad), 1, 1)));
        }
        for (const auto &bad : {change(base, "U:ASDE01", "U:bad!"), change(base, "0005000010000001", "A"),
                                change(base, "0005000010000001", ""), change(base, "2014", "2014x"),
                                change(base, "Solar Dash 8", "a\0b"s), change(base, "Solar Dash 8", ""),
                                change(base, "\t4\t", "\t1000\t"), change(base, "Wii U", "Wii\tU"),
                                change(base, "Solar Dash 8", std::string(8192, 'x'))}) {
            assert(!index.parse(file(bad, 1, 1)));
        }
        // A failed import cannot invalidate the active snapshot.
        assert(index.size() == 1 && index.installers() == 1 && index.at(0).title == "Solar Dash 8");
    }

    void localized() {
        Index index;
        const std::string row = "W:NAME01\t\tNAME01\tŌkami 1080°\tWii\tPAL\t\t\t\t\t¡Hīrō!|Ganz großes Kino!|空・星☆風Ⅱ|Shǐyòng\tGame\t\tokami 1080|hiro|ganz großes kino|空 星 風ⅱ|shiyong\n";
        assert(index.parse(file(row, 1, 0)));
        Query q;
        q.scope = Scope::All;
        for (const auto &name : {"ŌKAMI", "1080°", "okami 1080", "¡hīrō", "空・星", "空☆星", "空・星☆風Ⅱ", "Shǐyòng", "Ganz großes Kino!"}) {
            q.text = name;
            assert(index.search(q, {}) == std::vector<uint32_t>{0});
            assert(!index.approximate());
        }
        index.bind({{0x0005000010000001ULL, "Yūki★Sākuru", "", "Wii U", "USB", false, ""}});
        q.scope = Scope::Mine;
        q.text  = "yuki sakuru";
        assert(index.search(q, {}) == std::vector<uint32_t>{1});
    }

    void ranking() {
        // The first occurrence may be weaker than a later word, a localized
        // title or a live short name. Order by best match, then source order.
        Index index;
        constexpr uint64_t id = 0x0005000010000100ULL;
        index.bind({{id, "Grace", "", "Wii U", "USB", false, ""},
                    {id + 1, "Grace Race", "", "Wii U", "USB", false, ""},
                    {id + 2, "Solar Race", "", "Wii U", "USB", false, "Race Day"},
                    {id + 3, "Race Day", "", "Wii U", "USB", false, "Race"}});
        Query q;
        q.scope = Scope::All;
        q.text  = "race";
        assert(index.search(q, {}) == std::vector<uint32_t>({3, 2, 1, 0}));
        assert(!index.approximate());
    }

    void search() {
        Index index;
        assert(index.parse(file(base + edition + addon + other + classic, 5, 2)));
        constexpr uint64_t title = 0x0005000010000001ULL;
        const Live usb{title, "Solar Dash™ 8 Deluxe", "WUP-P-ASDE/0001", "Wii U", "USB", true, "Space Race"};
        const Live internal{title + 1, "Sun Racer", "WUP-P-ASDP/0001", "Wii U", "Console", false, ""};
        const Live app{0x0005000F10000002ULL, "Local Tool", "ASDE", "Homebrew", "SD", false, ""};
        const Live update{0x0005000E10000001ULL, "Update", "ASDE", "Wii U", "USB", false, ""};
        index.bind({usb, internal, app, update, usb});
        assert(index.size() == 6 && index.installers() == 2);
        assert(index.at(0).favorite && index.at(0).storage == "USB" && index.at(0).liveId == title);
        assert(index.at(1).liveId == title + 1 && !index.at(1).titleId);
        assert(!index.at(2).liveId && !index.at(3).liveId && !index.at(4).liveId);
        assert(index.at(5).key == "T:0005000F10000002");
        assert(index.facets(Facet::Year) == std::vector<std::string>({"2015", "2014", "2011", "2003"}));
        assert(index.facets(Facet::Genre).size() == 5);
        assert(index.facets(Facet::Publisher).size() == 4);
        assert(index.facets(Facet::Platform).size() == 4);
        Query q;
        auto find = [&](std::string term) {
            q.text = std::move(term);
            return index.search(q, {});
        };
        using Rows = std::vector<uint32_t>;
        assert(find("") == Rows({5, 0, 1}));
        assert(find("@USB solar") == Rows{0});
        assert(find("@console") == Rows{1});
        assert(find("@homebrew") == Rows{5});
        assert(find("Space Race") == Rows{0});
        assert(find("00050000-10000002") == Rows{1});
        assert(find("ASDP") == Rows{1});
        assert(find("asde01") == Rows{0});
        assert(find("SD8").size() == 2);
        assert(find("Planet").size() == 2);
        q.scope = Scope::Installers;
        assert(find("") == Rows({0, 2}));
        assert(find("0005000E10000001") == Rows{2});
        q.scope = Scope::All;
        assert(find("") == Rows({0, 1, 2, 3, 4, 5}));
        // Each filter must independently disable the unfiltered shortcut.
        q.platform = "GameCube";
        assert(find("") == Rows{3});
        q.platform.clear();
        q.publisher = "Bright";
        assert(find("") == Rows{4});
        q.publisher.clear();
        q.genre = "adventure";
        assert(find("") == Rows{0});
        q.genre.clear();
        q.year = 2015;
        assert(find("") == Rows{1});
        q.year    = 0;
        q.players = 3;
        assert(find("") == Rows{0});
        q.players = 0;
        assert(find("@vc Cafe") == Rows{4});
        assert(find("CAFÉ") == Rows{4});
        assert(find("cafe\xCC\x81") == Rows{4});
        assert(find("空") == Rows{3});
        assert(find("Pilot’s Cup") == Rows{0});
        assert(find("solar dash 8 deluxe").front() == 0);
        assert(find("skies") == Rows{3} && !index.approximate());
        for (auto typo : {"sikes", "skes", "skixes", "skiis"}) {
            assert(find(typo) == Rows{3} && index.approximate());
        }
        assert(find("solra dash").size() == 3 && index.approximate());
        assert(find("8 solra").size() == 2 && index.approximate());
        assert(find("9 solar").empty() && !index.approximate());
        assert(find("solra dsha").empty() && !index.approximate());
        assert(find("0005000010000004").empty());
        assert(find(std::string(257, 'x')).empty());
        q.platform  = "Wii U";
        q.publisher = "planet labs";
        q.genre     = "Adventure";
        q.year      = 2014;
        q.players   = 4;
        assert(find("") == Rows{0});
        ++q.players;
        assert(find("").empty());
        q              = {};
        q.scope        = Scope::All;
        q.wishlistOnly = true;
        assert(index.search(q, {}).empty());
        assert(index.search(q, {"U:ASDP01", "W:ASDE01", "T:missing"}) == Rows({1, 3}));

        // USB absent on the next scan. A previously matched title is once
        // again catalog-only, with no remaining ownership or display data.
        index.bind({});
        assert(index.size() == 5 && index.facets(Facet::Platform).size() == 3);
        assert(!index.at(0).liveId && index.at(0).storage.empty() && !index.at(0).favorite && index.at(0).title == "Solar Dash 8");
        assert(index.search({}, {}).empty());
        index.bind({internal});
        assert(index.size() == 5 && index.at(1).liveId == title + 1);

        // Duplicate products in either input, mismatched names or known
        // different IDs invalidate the product-only fallback.
        auto clone = internal;
        clone.id++;
        index.bind({internal, clone});
        assert(index.size() == 7 && !index.at(1).liveId);
        clone.title = "A custom inject";
        index.bind({clone});
        assert(index.size() == 6 && !index.at(1).liveId);
        clone = usb;
        clone.id++;
        index.bind({clone});
        assert(index.size() == 6 && !index.at(0).liveId);
        assert(index.parse(file(edition + change(change(edition, "U:ASDP01", "U:ASDP02"), "\tASDP01", "\tASDP02"), 2, 0)));
        index.bind({internal});
        assert(index.size() == 3 && !index.at(0).liveId && !index.at(1).liveId);
        Index local;
        local.bind({usb});
        assert(local.size() == 1 && local.at(0).liveId == title && local.search({}, {}).size() == 1);
    }

    void installedSources() {
        using GameSources::Group;
        using Ids = std::vector<uint64_t>;
        constexpr uint64_t game = 0x0005000010000000ULL;
        constexpr uint64_t tool = 0x0005000F10000001ULL;
        const auto row = [](uint64_t id, std::string product, std::string platform, std::string kind) {
            return "U:" + product + "\t" + (id ? titleIdText(id) : "") + "\t" + product + "\tTest game\t" + platform +
                   "\tUSA\t\t\t\t\t\t" + kind + "\t\ttest game\n";
        };
        // A four-letter product code can be shared across different editions.
        const auto catalog = base + edition + addon + other +
                             row(game + 3, "ASDE", "Wii U", "eShop") +
                             row(game + 4, "HABC", "Wii U", "Channel") +
                             row(game + 5, "FWAA", "NES", "VC-NES") +
                             row(game + 6, "VAAA", "Wii", "eShop") +
                             row(game + 7, "ACDE", "Wii U", "eShop") +
                             row(game + 8, "AAAA", "Wii U", "eShop") +
                             row(game + 9, "MNAA", "MSX", "VC-MSX") +
                             row(game + 10, "WWAA", "Wii U", "eShop") +
                             row(game + 11, "WXYZ", "Wii U", "eShop") +
                             row(game + 12, "BAAA", "Wii U", "eShop") +
                             row(0, "BZZZ", "Wii U", "eShop") +
                             "T:0005000010000010\t0005000010000010\tBXYZ\tTest game\tWii U\tUSA\t\t\t\t\t\teShop\tPackage\ttest game\n";
        Index index;
        assert(index.parse(file(catalog, 16, 3)));
        const std::vector<Live> live = {
                {game + 1, "Sun game", "WUP-P-ASDE/0001", "Wii U", "USB", false, ""},
                {game + 2, "Sun Racer", "WUP-P-ASDP", "Wii U", "Console", false, ""}, // Name + product fallback, no catalog ID.
                {game + 3, "Zoom", "WUP-P-ASDE/0001", "Wii U", "USB", false, ""},
                {game + 4, "Stream", "WUP-N-HABC", "Wii U", "Console", false, ""},
                {game + 5, "Virtual", "WUP-N-FWAA", "NES", "USB", false, ""},
                {game + 6, "Wii game", "WUP-N-VAAA", "Wii", "USB", false, ""},
                {game + 7, "Mismatch", "WUP-N-ZZZZ", "Wii U", "USB", false, ""},
                {game + 8, "Inject", "WUP-P-AAAA", "Wii", "USB", false, ""}, // Wii mode overrides donor metadata.
                {game + 9, "MSX game", "WUP-N-MNAA", "Wii U", "USB", false, ""},
                {game + 10, "Écho", "WUP-P-WWAA", "Wii U", "Console", false, ""},
                {game + 11, "echo", "WXYZ", "Wii U", "USB", false, ""},
                {game + 12, "Missing product", "", "Wii U", "USB", false, ""},
                {game + 13, "Test game", "WUP-P-BZZZ", "Wii U", "USB", false, ""},
                {game + 14, "Classic", "WUP-N-PAAE", "Game Boy Advance", "USB", false, ""},
                {game + 16, "Package", "WUP-P-BXYZ", "Wii U", "USB", false, ""},
                {tool, "App", "WUP-N-VAAA", "Homebrew", "SD", false, ""},
                {game + 3, "Duplicate", "", "Wii", "USB", false, ""},
                {0x0005001010000001ULL, "Settings", "", "Wii U", "Console", false, ""},
                {0x0005000E10000001ULL, "Patch", "", "Wii U", "USB", false, ""},
                {0x0005000C10000001ULL, "DLC", "", "Wii U", "USB", false, ""}};

        GameSources::Library library;
        assert(index.boundTitles().empty());
        library.rebuild(index, live);
        assert(library.titles(Group::Digital).empty()); // No live bindings yet.
        auto snapshot = live;
        const auto original = snapshot.data();
        index.bind(std::move(snapshot));
        assert(index.boundTitles().size() == live.size() && index.boundTitles().data() == original);
        assert(index.boundTitles().front().product == live.front().product);
        library.rebuild(index, index.boundTitles());
        assert(library.titles(Group::Native) == Ids{game + 1});
        assert(library.titles(Group::Digital) == Ids({game + 10, game + 11, game + 3}));
        assert(library.titles(Group::VC) == Ids({game + 14, game + 9, game + 5}));
        assert(library.titles(Group::Wii) == Ids({game + 8, game + 6}));
        assert(library.titles(Group::Apps) == Ids({tool, game + 4}));
        assert(library.titles(Group::Other) == Ids({game + 7, game + 12, game + 16, game + 2, game + 13}));
        assert(library.titles(Group::Count).empty());

        // A malformed code or conflicting publisher must not promote an
        // exact title-ID match to a catalog category.
        for (auto code : {"WUP-P-ASDE/ZZ99", "ASDE99", "WUP-P-ASDE/0?01", "WUP-P-ASDE-extra", "WUP-Q-ASDE"}) {
            auto changed = live.front();
            changed.product = code;
            index.bind({changed});
            library.rebuild(index, {changed});
            assert(library.titles(Group::Native).empty());
            assert(library.titles(Group::Other) == Ids{game + 1});
        }
        index.bind(live);

        // Never retain rows from the previous scan, even if a caller supplies
        // an older snapshot. Missing indexes still support platform browsing.
        library.rebuild(index, {live[2]});
        assert(library.titles(Group::Digital) == Ids{game + 3});
        assert(library.titles(Group::Native).empty());
        index.bind({});
        assert(index.boundTitles().empty());
        library.rebuild(index, live);
        for (int i = 0; i < static_cast<int>(Group::Count); ++i) assert(library.titles(static_cast<Group>(i)).empty());
        Index offline;
        offline.bind(live);
        library.rebuild(offline, offline.boundTitles());
        assert(library.titles(Group::Native).empty() && library.titles(Group::Digital).empty());
        assert(library.titles(Group::VC) == Ids({game + 14, game + 5}));
        assert(library.titles(Group::Wii) == Ids({game + 8, game + 6}));
        assert(library.titles(Group::Apps) == Ids{tool});
        assert(library.titles(Group::Other).size() == 11);
    }

    template<typename F>
    int64_t micros(F operation) {
        const auto start = std::chrono::steady_clock::now();
        operation();
        return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    }

    void benchmark(const char *path) {
        std::ifstream input(path, std::ios::binary);
        assert(input);
        std::string bytes(std::istreambuf_iterator<char>(input), {});
        Index index;
        auto parse = micros([&] { assert(index.parse(std::move(bytes))); });
        Query q;
        q.scope            = Scope::All;
        const auto entries = index.size();
        std::vector<Live> live;
        for (unsigned i = 0; i < 1000; ++i) {
            live.push_back({0x00050000FA000001ULL + i, "Fallback " + std::to_string(i), "", "Wii U", "USB", false, ""});
        }
        auto bind = micros([&] { index.bind(std::move(live)); });
        assert(index.search({}, {}).size() == 1000);
        assert(index.search(q, {}).size() == index.size());
        q.scope = Scope::Installers;
        assert(index.search(q, {}).size() == index.installers());
        std::cout << entries << " index records, " << index.installers() << " installers, parse " << parse << " us, 1000 live bindings " << bind << " us\n";
        q.scope = Scope::All;
        for (auto word : {"", "mario", "zelda", "mairo kart", "@usb", "no such title 456789"}) {
            q.text = word;
            std::vector<uint32_t> hits;
            const auto duration = micros([&] {
                for (int i = 0; i < 20; ++i) hits = index.search(q, {});
            });
            std::cout << word << " " << hits.size() << " hits, mean " << duration / 20.0 << " us\n";
        }
    }
} // namespace

int main(int argc, char **argv) {
    invalid();
    localized();
    ranking();
    search();
    installedSources();
    if (argc == 2) benchmark(argv[1]);
    std::cout << "Offline library PASS for scope boundaries, aliases, spelling, filters, wishlist and live bindings\n";
}
