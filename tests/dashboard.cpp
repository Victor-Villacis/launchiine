#include "gui/Dashboard.h"
#include "game/CoverQueue.h"
#include <cassert>
#include <cstdio>
#include <numeric>
#include <set>

using Dashboard::Rows;
using GamePicker::Move;
using QuickSettings::FirstRow;

void collections() {
    QuickSettings::State prefs;
    prefs.favorites = {9, 3, 21, 72}; // Includes one member of a folder and a missing title.
    prefs.recent    = {11, 9, 17, 72};
    std::vector<uint64_t> main(20);
    std::iota(main.begin(), main.end(), 1);
    Rows rows;
    auto present = [](uint64_t id) { return id <= 21; };
    for (auto kind : {FirstRow::Favorites, FirstRow::Recent, FirstRow::Library}) {
        auto ids       = main;
        prefs.firstRow = kind;
        rows.populate(ids, prefs, present);
        assert(rows[0].kind == kind);
        assert(ids.size() == 21);
        std::set<uint64_t> unique(ids.begin(), ids.end());
        assert(unique.size() == 21 && !unique.count(72) && unique.count(21));
        for (int row = 0; row < Dashboard::ROWS; ++row) {
            const auto &shelf = rows[row];
            assert(shelf.count() == (shelf.kind == FirstRow::Library ? 16 : shelf.kind == FirstRow::Recent ? 2
                                                                                                           : 3));
            assert(rows.move(shelf.begin, Move::Left) == -1);
            assert(rows.move(shelf.end - 1, Move::Right) == -1);
            assert(rows.move(shelf.begin, Move::Right) == shelf.begin + 1);
            assert(rows.move(shelf.begin, Move::PreviousPage) == -1);
            assert(rows.move(shelf.end - 1, Move::NextPage) == -1);
            if (shelf.count() == 16) {
                assert(rows.move(shelf.begin + 14, Move::NextPage) == shelf.end - 1);
                assert(rows.move(shelf.end - 1, Move::PreviousPage) == shelf.begin + 10);
            }
            for (int i = shelf.begin; i < shelf.end; ++i) {
                rows.focus(i);
                assert(shelf.first() <= i && i < shelf.limit());
                assert(shelf.limit() - shelf.first() <= 5);
            }
        }
        assert(rows.move(rows[2].end - 1, Move::Up) == rows[1].end - 1);
        assert(rows.move(0, Move::Down) == rows[1].end - 1);
        assert(rows.move(0, Move::Up) == -1);
        assert(rows.move(-1, Move::Right) == -1);
    }

    // Empty rows are visible, but keyboard focus jumps over them.
    prefs.firstRow = FirstRow::Favorites;
    prefs.history  = false;
    auto ids       = main;
    rows.populate(ids, prefs, present);
    assert(rows[1].count() == 0);
    assert(rows[2].contains(rows.move(0, Move::Down)));
    assert(rows[0].contains(rows.move(rows[2].begin, Move::Up)));
    assert(rows[1].first() == rows[1].limit());
}

void reachability() {
    for (int n : {0, 1, 5, 6, 15, 16, 299, 300, 301, 317, 1999}) {
        Rows rows;
        QuickSettings::State prefs;
        std::vector<uint64_t> ids(n);
        std::iota(ids.begin(), ids.end(), 1);
        rows.populate(ids, prefs, [](uint64_t) { return true; });
        assert(rows[2].count() == n);
        GamePicker::Layout view;
        view.replace(ids);
        for (int i = 0; i < n; ++i) {
            rows.focus(i);
            assert(rows[2].first() <= i && i < rows[2].limit());
            assert(rows.move(i, Move::Right) == (i + 1 == n ? -1 : i + 1));
            assert(rows.move(i, Move::Left) == i - 1);
            assert(view.onPage(ids[i], i / GamePicker::PER_PAGE));
        }
        assert(rows.move(0, Move::Up) == -1);
        assert(rows.move(0, Move::Down) == -1);
        // Even a six-game collection needs arrows to reach its last game by touch.
        int shown = 0;
        for (int slot = n ? 0 : -1; slot >= 0; slot = rows.move(slot, Move::NextPage)) {
            rows.focus(slot);
            assert(rows[2].first() == shown);
            shown = rows[2].limit();
            assert(rows.move(slot, Move::PreviousPage) == (slot >= 5 ? slot - 5 : -1));
        }
        assert(shown == n);
    }
}

// Match TitleCatalog's current, next, previous page order. Filling a
// neighbor after paging backwards must not evict already visible posters.
void pageBack() {
    CoverQueue queue;
    auto source = std::make_shared<GameDb::Cover>();
    CoverQueue::Image selected;
    for (int page : {0, 1, 2, 1, 0, 2, 1}) {
        std::vector<std::string> keys;
        for (int p : {page, page + 1, page - 1}) {
            if (p < 0) continue;
            for (int i = 0; i < GamePicker::PER_PAGE; ++i) keys.push_back(std::to_string(p * GamePicker::PER_PAGE + i));
        }
        queue.prefetch(keys);
        queue.request(keys.front(), selected);
        for (;;) {
            auto key = queue.takeNext();
            if (key.empty()) break;
            queue.publish(key, source);
        }
        for (const auto &key : keys) assert(queue.peek(key) == source);
    }
}

void covers() {
    CoverQueue queue;
    auto source    = std::make_shared<GameDb::Cover>();
    source->width  = 480;
    source->height = 1024;
    GameDb::Cover preview;
    assert(!Dashboard::thumbnail(*source, preview));
    source->pixels.resize(480 * 1024, 0x1234);
    queue.publish("cached", source);
    CoverQueue::Image selected;
    queue.request("selected", selected);
    assert(!queue.peek("missing") && queue.peek("cached") == source);
    assert(queue.takeNext() == "selected");
    assert(Dashboard::thumbnail(*queue.peek("cached"), preview));
    assert(preview.height == 164 && preview.width == 76);
    assert(preview.pixels.size() == 76 * 164 && preview.pixels.back() == 0x1234);
    queue.invalidate("cached");
    assert(!queue.peek("cached"));
    source->width  = 480;
    source->height = 1;
    source->pixels.resize(480);
    assert(Dashboard::thumbnail(*source, preview) && preview.width == 128 && preview.height == 1);
    source->width = 0;
    assert(!Dashboard::thumbnail(*source, preview));
}

int main() {
    collections();
    reachability();
    pageBack();
    covers();
    puts("Dashboard PASS (custom rows, navigation, late titles, bounded cover previews and cache priority)");
}
