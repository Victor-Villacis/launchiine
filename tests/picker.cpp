#include "gui/GamePicker.h"
#include "gui/GridViewport.h"
#include "gui/PickerIndex.h"
#include <cassert>
#include <cstdio>
#include <numeric>
#include <random>
#include <tuple>

using namespace GamePicker;

static void search() {
    constexpr uint64_t id = 0x000500001010EC00ULL;
    const auto text       = normalizeForSearch("Straße / Café\nRacer: Night Run");
    const auto code       = "WUP-P-AMKE/0001";
    assert(Query("...\t").text.empty());
    assert(Query("RUN cafe").matches(text, id, code));
    assert(Query("cafe\u0301 night").matches(text, id, code));
    assert(Query("レーサー").matches(normalizeForSearch("東京レーサー"), id, code));
    assert(!Query("race day").matches(text, id, code));
    assert(Query("amke").matches(text, id, code));
    assert(!Query("AMKE").matches(text, id, "WUP-P-AMKP/0001"));
    assert(!Query("AMKE").matches(text, id, "AMKE"));
    assert(!Query("1").matches(text, id, code));
    assert(Query("000500001010ec00").matches(text, id, code));
    assert(Query("00050000-1010EC00").matches("", id, ""));
    assert(!Query("00050000-1010EC00").matches(text, id + 1, code));
    assert(!Query("000500001010eczz").matches(text, id, code));

    const auto tags = normalizeForSearch("vc virtual console tg16 turbografx 16 USB");
    assert(!Query("1").matches(" racer ", id, code, tags));
    assert(!Query("s").matches(" racer ", id, code, tags));
    assert(!Query("16").matches(" racer ", id, code, tags));
    assert(Query("16").matches(" racer 16 ", id, code, tags));
    assert(Query("USB racer").matches(" racer ", id, code, tags));
    assert(Query("tg16").matches(" racer ", id, code, tags));
    assert(!Query("nes").matches(" racer ", id, code, " snes "));
    assert(Query(" @usb 00050000-1010EC00").matches(" racer ", id, code, tags));
    assert(!Query(" @usb 00050000-1010EC00").matches(" racer ", id, code, " internal "));
    assert(Query("@snes world").matches(" super world ", id, code, " snes "));
    assert(!Query("@snes super").matches(" world ", id, code, " snes super nintendo "));
}

static void relevance() {
    const Query q("@usb café run");
    constexpr uint64_t game = 0x000500001010EC00ULL;
    assert(q.rank(" cafe run ", game, "", " usb ") == Rank::Exact);
    assert(q.rank(" cafe runner ", game, "", " usb ") == Rank::Prefix);
    assert(q.rank(" a cafe runner ", game, "", " usb ") == Rank::Word);
    assert(q.rank(" run at cafe ", game, "", " usb ") == Rank::Word);
    assert(q.rank(" outrun cafe ", game, "", " usb ") == Rank::Substring);
    assert(q.rank(" cafe run ", game, "", " console ") == Rank::None);
    assert(q.rank(" cafe run deluxe ", game, "", " usb ", " cafe run ") == Rank::Exact);
    assert(q.rank(" runner ", game, "", " usb ", " cafe ") == Rank::Word);
    assert(Query("run").rank(" outrun runner ", game, "") == Rank::Word);
    assert(Query("00050000-1010ec00").rank(" cafe ", game, "") == Rank::Identity);
    assert(Query("AmKe").rank(" cafe ", game, "WUP-P-AMkE/0001") == Rank::Identity);
    assert(Query("gba").rank(" cafe ", game, "", " gba ") == Rank::Metadata);
    assert(Query("@usb").rank(" cafe ", game, "", " usb ") == Rank::Metadata);

    const auto name = normalizeForSearch("Racing: Mountain Kart 8 Deluxe");
    assert(Query("MK8").rank(name, game, "") == Rank::Initials);
    assert(Query("rmk8").matches(name, game, ""));
    assert(Query(" @USB mk8").matches(" deluxe ", game, "", " usb ", name));
    assert(!Query("@console mk8").matches(name, game, "", " usb "));
    assert(!Query("mk").matches(name, game, ""));
    assert(!Query("mkd").matches(name, game, ""));
    assert(!Query("123").matches(" 1 2 3 ", game, ""));
    assert(!Query("rmk").matches(" racing mountain ", game, "", "", " kart "));
    assert(Query("abc").rank(" alpha alpha beta cup ", game, "") == Rank::Initials);
    assert(Query("abc").rank(" abc deluxe ", game, "") == Rank::Prefix);
}

// Check every result and tie, including one title arriving with a new
// product code. Keep the large library test independent of wall time.
static void rankedLibrary() {
    constexpr size_t count    = 4096;
    constexpr uint64_t first  = 0x0005000010000000ULL;
    const std::string names[] = {" quick dark hill ", " hill ", " a hill ", " downhill ", " hill race ", " empty ", " high ice lake loop ", " z "};
    Index library;
    std::vector<Index::Entry> entries{{Folders::FOLDER_HOMEBREW, 0, false, " homebrew "}};
    for (size_t i = count; i-- > 0;) {
        entries.push_back({first + i, i % 3 ? 0 : Folders::FOLDER_HOMEBREW, false, names[i % 8]});
    }
    library.rebuild(std::move(entries));
    const auto original = library.browse(0);
    const Query query("hill");
    for (bool arrived : {false, true}) {
        size_t calls = 0;
        auto results = rankedSearch(library, [&](uint64_t id) {
            assert(id >= first && id < first + count);
            ++calls;
            const auto i = id - first;
            return query.rank(names[i % 8], id, arrived && !i ? "WUP-P-HILL" : "", i % 8 == 7 ? " hill " : "");
        });
        assert(calls == count);
        std::vector<uint64_t> expected;
        if (arrived) expected.push_back(first);
        for (auto group : {1, 4, 2, 0, 3, 6, 7}) {
            for (size_t i = group; i < count; i += 8) {
                if (i || !arrived) expected.push_back(first + i);
            }
        }
        assert(results == expected);
        assert(library.browse(0) == original);
    }
    assert(rankedSearch(library, [](uint64_t) { return Rank::None; }).empty());
    assert(rankedSearch(library, [](uint64_t) { return Rank::Metadata; }).size() == count);
}

// Reference the original order without depending on the production sort,
// bucket implementation or container iteration order. Empty names occur
// during cold starts and repeated names are common across regions.
static void differentialIndex() {
    constexpr uint64_t base  = 0x0005000010000000ULL;
    constexpr uint64_t user  = Folders::USER_FOLDER_BASE + 7;
    const uint64_t folders[] = {0, Folders::FOLDER_SYSTEM, Folders::FOLDER_USB, user};
    const char *names[]      = {"", " a ", " b ", " café ", " 東京 ", " z "};
    Index index;
    std::mt19937 random(275);
    for (size_t n : {0, 1, 15, 16, 180, 299, 300, 301, 4096, 31, 0}) {
        for (const bool identical : {false, true}) {
            std::vector<Index::Entry> entries;
            for (size_t i = 0; i < n; ++i) {
                entries.push_back({base + i, folders[random() % 4], random() % 5 == 0, identical ? "" : names[random() % 6]});
            }
            auto input = entries;
            for (auto folder : folders) {
                if (folder) input.push_back({folder, 0, false, " folder "});
            }
            std::shuffle(input.begin(), input.end(), random);
            index.rebuild(std::move(input));
            assert(!index.hasTitles(0));
            std::vector<uint64_t> visible;
            for (auto folder : folders) {
                if (!folder) continue;
                const bool present = std::any_of(entries.begin(), entries.end(), [folder](const auto &e) { return e.folder == folder; });
                assert(index.hasTitles(folder) == present);
                if (present) visible.push_back(folder);
            }
            std::vector<uint64_t> ids(n);
            std::iota(ids.begin(), ids.end(), base);
            std::sort(ids.begin(), ids.end(), [&](uint64_t a, uint64_t b) {
                const auto &x = entries[a - base], &y = entries[b - base];
                return std::make_tuple(!x.system, x.name, a) < std::make_tuple(!y.system, y.name, b);
            });
            for (auto folder : folders) {
                std::vector<uint64_t> expected;
                if (!folder) expected = visible;
                for (auto id : ids) {
                    if (entries[id - base].folder == folder) expected.push_back(id);
                }
                assert(index.browse(folder) == expected);
            }
            // Change rank in place as tags, product codes and aliases arrive.
            // This also tests a single 4096-way name tie spanning both groups.
            for (int update = 0; update < 5; ++update) {
                std::vector<Rank> scores(n);
                for (auto &score : scores) score = static_cast<Rank>(random() % 8);
                std::vector<uint64_t> expected;
                for (auto id : ids) {
                    if (scores[id - base] != Rank::None) expected.push_back(id);
                }
                std::stable_sort(expected.begin(), expected.end(), [&](uint64_t a, uint64_t b) { return scores[a - base] < scores[b - base]; });
                for (bool alphabetical : {false, true}) {
                    if (alphabetical) {
                        std::stable_sort(expected.begin(), expected.end(), [&](uint64_t a, uint64_t b) { return entries[a - base].name < entries[b - base].name; });
                    }
                    std::vector<int> visits(n);
                    const auto actual = rankedSearch(
                            index, [&](uint64_t id) {
                                assert(id >= base && id < base + n);
                                ++visits[id - base];
                                return scores[id - base];
                            },
                            alphabetical);
                    assert(actual == expected);
                    assert(std::count(visits.begin(), visits.end(), 1) == (int) n);
                }
            }
        }
    }
}

static void libraryOrder() {
    constexpr auto system   = Folders::FOLDER_SYSTEM;
    constexpr auto homebrew = Folders::FOLDER_HOMEBREW;
    constexpr auto puzzle   = Folders::USER_FOLDER_BASE + 1;
    constexpr auto action   = Folders::USER_FOLDER_BASE + 2;
    constexpr auto empty    = Folders::USER_FOLDER_BASE + 3;
    Index library;
    std::vector<Index::Entry> entries{
            {puzzle, 0, false, " puzzle "},
            {empty, 0, false, " empty "},
            {42, 0, false, " racer "},
            {6, puzzle, false, " bricks "},
            {32, 0, true, " settings "},
            {4, system, true, " daily log "},
            {homebrew, 0, false, " homebrew "},
            {5, action, false, " adventure "},
            {system, 0, false, " system "},
            {7, homebrew, false, " tools "},
            {action, 0, false, " action "},
            {9, 0, false, " racer "},
            {8, puzzle, false, " blocks "}};
    library.rebuild(entries);
    const std::vector<uint64_t> root{system, homebrew, action, puzzle, 32, 9, 42};
    assert(library.browse(0) == root);
    assert(!library.hasTitles(empty) && library.browse(empty).empty());
    assert((library.browse(puzzle) == std::vector<uint64_t>{8, 6}));

    // Search spans all folders. A late product code can expose a title
    // without sorting again or changing the folder being browsed.
    Query find("amke");
    std::string productCode;
    const auto searchAll = [&]() {
        return rankedSearch(library, [&](uint64_t id) {
            assert(!Folders::isFolder(id));
            return find.rank("", id, id == 5 ? productCode : "");
        });
    };
    assert(searchAll().empty());
    productCode = "WUP-P-AMKE/0001";
    assert((searchAll() == std::vector<uint64_t>{5}));
    assert(library.browse(0) == root);
    assert((rankedSearch(library, [](uint64_t) { return Rank::Metadata; }) ==
            std::vector<uint64_t>{4, 32, 5, 8, 6, 9, 42, 7}));

    // Rename a folder and move the last title out of another.
    for (auto &entry : entries) {
        if (entry.id == puzzle) {
            entry.name = " abc ";
        }
        if (entry.id == 5) {
            entry.folder = 0;
        }
    }
    library.rebuild(entries);
    assert(!library.hasTitles(action));
    assert((library.browse(0) == std::vector<uint64_t>{system, homebrew, puzzle, 32, 5, 9, 42}));
    // The first late USB title makes a previously empty folder visible.
    entries.push_back({12, action, false, " voyage "});
    library.rebuild(entries);
    assert((library.browse(0) == std::vector<uint64_t>{system, homebrew, puzzle, action, 32, 5, 9, 42}));
    library.rebuild({});
    assert(library.browse(0).empty() && !library.hasTitles(action));
}

static void storageGroups() {
    constexpr auto console = Folders::FOLDER_CONSOLE;
    constexpr auto usb     = Folders::FOLDER_USB;
    constexpr auto user    = Folders::USER_FOLDER_BASE + 8;
    Index library;
    std::vector<Index::Entry> entries{
            {usb, 0, false, " usb games "},
            {console, 0, false, " console games "},
            {user, 0, false, " usb games "},
            {11, user, false, " same title "},
            {10, console, false, " same title "},
            {8, 0, false, " unknown device "}};
    library.rebuild(entries);
    assert((library.browse(0) == std::vector<uint64_t>{console, user, 8}));
    entries.push_back({12, usb, false, " same title "});
    library.rebuild(entries);
    assert((library.browse(0) == std::vector<uint64_t>{console, usb, user, 8}));
    assert((library.browse(usb) == std::vector<uint64_t>{12}));
    assert((library.browse(user) == std::vector<uint64_t>{11}));
    assert((rankedSearch(library, [](uint64_t) { return Rank::Metadata; }) == std::vector<uint64_t>{10, 11, 12, 8}));
}

static void focusAfterMove() {
    Layout view;
    assert(view.pageCount() == 1);
    assert(view.neighborOf(4) == 0);
    assert(view.chooseFrom({4, 7}, 10) == 0);
    view.replace({4});
    assert(view.neighborOf(4) == 0);
    view.replace({4, 8, 10});
    assert(view.neighborOf(6) == 0);
    assert(view.neighborOf(8) == 10);
    assert(view.neighborOf(10) == 8);
    assert(view.chooseFrom({6, 10, 8}, 4) == 10);
    assert(view.chooseFrom({6}, 8) == 8);
    assert(view.chooseFrom({6}, 7) == 4);
}

static void delayedMatch() {
    Layout view;
    assert(view.choose(77) == 0);
    assert(!view.onPage(77, 0));
    assert(view.move(77, Move::Right) == 0);
    std::vector<uint64_t> matches(15);
    std::iota(matches.begin(), matches.end(), 2);
    assert(view.replace(matches));
    assert(view.pageCount() == 1);
    assert(view.choose(0) == 2);
    assert(view.onPage(16, 0));
    assert(!view.replace(matches));
    // A short name arrives. The already sorted first game now joins the matches.
    matches.insert(matches.begin(), 1);
    assert(view.replace(matches));
    assert(view.pageCount() == 2);
    assert(view.choose(16) == 16);
    assert(!view.onPage(16, 0));
    assert(view.onPage(16, 1));
    assert(view.offset(16) == 15);
    // A cached slot must never select a stale ID after USB or search changes.
    assert(view.offset(16, 14) == 15 && view.offset(16, 15) == 15);
    assert(view.onPage(16, 1, 14) && !view.onPage(16, 0, 14));
    assert(view.moveSlot(-1, Move::Right) == -1 && view.moveSlot(16, Move::Left) == -1);
    assert(view.replace({13, 14, 15}));
    assert(view.offset(16, 15) == -1 && view.offset(14, 13) == 1);
    assert(!view.onPage(16, 1, 15));
    assert(view.choose(16) == 13);
    assert(view.choose(16, 15) == 15);
    assert(view.choose(14, 15) == 14);
    assert(view.move(16, Move::Left) == 0);
    assert(!view.onPage(16, 0));
    assert(view.replace({}));
    assert(view.choose(14, 15) == 0);
}

static void controls() {
    Layout view;
    std::vector<uint64_t> titles(17);
    std::iota(titles.begin(), titles.end(), 1);
    view.replace(titles);
    assert(view.move(5, Move::Right) == 16);
    assert(view.move(16, Move::Left) == 5);
    assert(view.move(15, Move::Right) == 16);
    assert(view.move(17, Move::Right) == 0);
    assert(view.move(12, Move::NextPage) == 17);
    assert(view.move(17, Move::PreviousPage) == 2);
    assert(view.move(17, Move::Down) == 0);
    assert(view.move(16, Move::Up) == 0);
    assert(view.move(11, Move::Left) == 0);
    assert(view.move(6, Move::Up) == 1);
    titles.resize(7);
    view.replace(titles);
    assert(view.move(5, Move::Down) == 7);
    assert(view.move(7, Move::Down) == 0);
}

static void pageEdges() {
    Layout view;
    for (int count = 1; count <= 4096; ++count) {
        std::vector<uint64_t> ids(count);
        std::iota(ids.begin(), ids.end(), 1);
        view.replace(std::move(ids));
        const int start = (count - 1) / PER_PAGE * PER_PAGE;
        const int lastRow = (count - 1 - start) / COLS;
        // Every possible final-page shape at every library size. The first
        // column is always a way back, even when the old row no longer exists.
        for (int row = 0; row < ROWS; ++row) {
            const int edge = start + row * COLS;
            assert(view.moveSlot(edge, Move::Left) == (start && row <= lastRow ? edge - PER_PAGE + COLS - 1 : -1));
            assert(view.moveSlot(edge + COLS - 1, Move::Right) == -1);
            if (!start) continue;
            const int old = edge - PER_PAGE + COLS - 1;
            const int destination = start + std::min(row, lastRow) * COLS;
            assert(view.moveSlot(old, Move::Right) == destination);
            assert(view.moveSlot(destination, Move::Left) == destination - PER_PAGE + COLS - 1);
        }
        for (int slot = start; slot < count; ++slot) {
            assert(view.moveSlot(slot, Move::NextPage) == -1);
            assert(view.moveSlot(slot, Move::PreviousPage) == (start ? slot - PER_PAGE : -1));
            if (slot == count - 1) assert(view.moveSlot(slot, Move::Right) == -1);
        }
        if (start) {
            for (int old = start - PER_PAGE; old < start; ++old) {
                assert(view.moveSlot(old, Move::NextPage) == std::min(count - 1, old + PER_PAGE));
            }
        }
    }
    std::puts("Classic edges PASS (all rows, 1–4096 titles, short last rows, L/R and horizontal crossing)");
}

static void pointing() {
    using Target = GridPointer::Target;
    // No controller fall-through on a blank pointed click, a missing A edge
    // or a lost tracking sample. GamePad and unpointed A still launch.
    assert(GridPointer::target(true, true, false, true, false) == Target::Tile);
    assert(GridPointer::target(true, false, false, true, true) == Target::None);
    assert(GridPointer::target(true, true, false, false, true) == Target::None);
    assert(GridPointer::target(true, true, false, false, false) == Target::Selection);
    assert(GridPointer::target(false, true, false, true, true) == Target::Selection);
    assert(GridPointer::target(false, false, true, true, false) == Target::Tile);
    assert(GridPointer::target(false, false, true, false, true) == Target::None);

    Layout view;
    view.replace({11, 12, 13});
    assert(view.occupies(12, 1, 0));
    assert(!view.occupies(12, 0, 0) && !view.occupies(12, 1, 1));
    assert(!view.occupies(12, -1, 0) && !view.occupies(12, 30, 2));
    view.replace({11, 13, 12});
    assert(view.onPage(12, 0, 1) && !view.occupies(12, 1, 0));
    for (int remote = 1; remote <= 4; ++remote) {
        const int other = remote % 4 + 1;
        GridPointer p;
        assert(!p.confirm(remote, 12, 2)); // already highlighted on arrival
        p.observe(remote, true, true);
        p.observe(other, true, false);
        assert(!p.confirm(remote, 12, 2)); // no release from the owner
        p.observe(remote, true, false);
        assert(p.confirm(remote, 12, 2));
        assert(!p.confirm(remote, 12, 2)); // one activation per pair
        p.observe(remote, true, false);
        assert(!p.confirm(other, 12, 2));
        p.observe(other, true, false);
        assert(!p.confirm(other, 13, 2)); // different title after data refresh
        p.observe(other, true, false);
        assert(!p.confirm(other, 13, 1)); // same title in a different slot
        p.observe(other, false, false); // IR interruption or disconnect
        assert(!p.confirm(other, 13, 1));
        p.observe(other, true, false);
        p.clear(); // menu, navigation, layout change or blank press
        assert(!p.confirm(other, 13, 1));
        assert(!p.confirm(other, 0, 1) && !p.confirm(0, 13, 1) && !p.confirm(5, 13, 1));

        // Select a peeking tile, release during the scroll and confirm it
        // only once it has reached its final position.
        for (int row = 0; row < ROWS; ++row) {
            const int slot = PER_PAGE + COLS * row;
            const uint64_t id = slot + 1;
            GridViewport grid;
            grid.select(0, false);
            assert(!p.confirm(remote, id, slot));
            grid.select(1, true);
            p.observe(remote, true, false);
            assert(!grid.settled(1));
            while (grid.advance()) {}
            assert(grid.settled(1) && p.confirm(remote, id, slot));
        }
    }
    std::puts("TV pointing PASS (four Remotes, two presses, lost tracking, slot changes, page transitions)");
}

static void reachability(int count) {
    std::vector<uint64_t> titles(count);
    std::iota(titles.begin(), titles.end(), 1);
    Layout view;
    view.replace(titles);
    assert(view.pageCount() == (titles.size() + PER_PAGE - 1) / PER_PAGE);
    std::vector<uint64_t> queue{titles.front()};
    std::vector<bool> seen(count + 1);
    seen[1] = true;
    for (size_t i = 0; i < queue.size(); ++i) {
        for (Move direction : {Move::Left, Move::Right, Move::Up, Move::Down, Move::PreviousPage, Move::NextPage}) {
            auto next       = view.move(queue[i], direction);
            const auto slot = view.moveSlot((int32_t) queue[i] - 1, direction);
            assert(slot == (int32_t) next - 1);
            assert(next != queue[i] && next <= titles.size());
            if (next != 0 && !seen[next]) {
                seen[next] = true;
                queue.push_back(next);
            }
        }
    }
    assert(queue.size() == titles.size());
}

// Exhaustively scan the old full layout and compare it with the small
// set of buttons that now reaches GuiFrame. Check the outermost pixel of
// each hover halo, and both pointer hit areas, during real page easing.
static void viewport() {
    GridViewport grid;
    constexpr int pages = (4096 + PER_PAGE - 1) / PER_PAGE;
    int offset          = 0;
    auto check          = [&](int count, bool covers = false, bool searching = false) {
        struct Cell {
            int index, x, y;
        };
        std::vector<Cell> cells;
        grid.place(count, 1280, covers, searching, [&](uint32_t index, int x, int y) {
            assert(index < uint32_t(count * PER_PAGE));
            assert(std::abs(x) <= 768);
            if (!cells.empty()) assert(cells.back().index < int(index));
            cells.push_back({int(index), x, y});
                 });
        assert(!cells.empty() && cells.size() <= 24);
        for (int i = 0; i < count * PER_PAGE; ++i) {
            if (covers && i / PER_PAGE != offset / 990) continue;
            const int x   = (i / PER_PAGE) * 990 - offset + (i % 5 - 2) * (covers ? 182 : 192);
            const int row = i % PER_PAGE / 5;
            const int y   = covers || searching ? 164 - row * 170 : 222 - row * 192;
            // 128 x 1.45 x 110% / 2 = 102.08. No part of a tile may disappear.
            if (std::abs(x) > 640 + 103) continue;
            auto match = std::find_if(cells.begin(), cells.end(), [&](auto c) { return c.index == i; });
            assert(match != cells.end() && match->x == x && match->y == y);
        }
        return cells.size();
    };
    for (int page = 0; page < pages; ++page) {
        grid.select(page, false);
        offset = page * 990;
        assert(grid.settled(page));
        const size_t expected = page == 0 || page == pages - 1 ? 18 : 21;
        assert(check(pages) == expected && check(pages, false, true) == expected);
        assert(check(pages, true) == 15);
    }

    // The adjacent edge columns are selectable on either display.
    // Moving to that page cannot launch until the final position settles.
    grid.select(12, false);
    offset = 12 * 990;
    for (int x : {-639, -606, -544, 544, 606, 639}) {
        int hits = 0;
        grid.place(pages, 1280, false, false, [&](uint32_t index, int cx, int cy) {
            if (std::abs(x - cx) >= 64 || std::abs(30 - cy) >= 64) return;
            assert(index == (x < 0 ? 11 * PER_PAGE + 9 : 13 * PER_PAGE + 5));
            ++hits;
        });
        assert(hits == 1);
    }
    for (int page : {13, 12, 11, 10, 9, 0, pages - 1, pages / 2}) {
        grid.select(page, true);
        for (int ticks = 0; offset != page * 990; ++ticks) {
            assert(ticks < 64 && !grid.settled(page));
            int diff = page * 990 - offset;
            int step = std::min(std::abs(diff), std::max(8, std::abs(diff) / 5));
            offset += diff < 0 ? -step : step;
            assert(grid.advance());
            check(pages);
        }
        assert(grid.settled(page) && !grid.advance());
    }

    // Entering a one-page folder, search or empty result from the last
    // page used to show an empty, unresponsive grid while it scrolled.
    for (int i = 0; i < 500; ++i) {
        grid.select(pages - 1, false);
        grid.select(pages - 2, true);
        assert(grid.advance());
        grid.layoutChanged();
        assert(!grid.settled(0) && !grid.advance());
        grid.select(0, true);
        offset = 0;
        assert(grid.settled(0) && check(1, false, i % 2) == 15);
        grid.layoutChanged();
        grid.select(pages - 1, true);
        offset = (pages - 1) * 990;
        assert(grid.settled(pages - 1) && check(pages) == 18);
    }
    std::puts("Viewport PASS (274 pages, 500 layout round trips, pointer edges, transition guards, 21 attached vs 45 on interior pages)");
}

int main() {
    search();
    relevance();
    rankedLibrary();
    differentialIndex();
    libraryOrder();
    storageGroups();
    focusAfterMove();
    delayedMatch();
    controls();
    pageEdges();
    pointing();
    viewport();
    for (int size : {1, 2, 5, 6, 10, 14, 15, 16, 17, 29, 30, 31, 181, 299, 300, 301, 317, 409, 700}) {
        reachability(size);
    }
    std::puts("Picker PASS (4,096-title ranking, A-Z ties, initials, folders, delayed matches, navigation and reachability through 700 titles)");
}
