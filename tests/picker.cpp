#include "gui/GamePicker.h"
#include <cassert>
#include <cstdio>
#include <numeric>

using namespace GamePicker;

static void search() {
    constexpr uint64_t id = 0x000500001010EC00ULL;
    const auto text = normalizeForSearch("Straße / Café\nRacer: Night Run");
    const auto code = "WUP-P-AMKE/0001";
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
}

static void delayedMatch() {
    Layout view;
    assert(view.choose(77) == 0);
    assert(!view.onPage(77, 0));
    assert(view.move(77, Move::Right) == 0);
    std::vector<uint64_t> matches(15);
    std::iota(matches.begin(), matches.end(), 2);
    assert(view.replace(matches));
    assert(view.choose(0) == 2);
    assert(view.onPage(16, 0));
    assert(!view.replace(matches));
    // A short name arrives. The already sorted first game now joins the matches.
    matches.insert(matches.begin(), 1);
    assert(view.replace(matches));
    assert(view.choose(16) == 16);
    assert(!view.onPage(16, 0));
    assert(view.onPage(16, 1));
    assert(view.offset(16) == 15);
    assert(view.replace({13, 14, 15}));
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
    assert(view.move(15, Move::Right) == 17);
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

static void reachability(int count) {
    std::vector<uint64_t> titles(count);
    std::iota(titles.begin(), titles.end(), 1);
    Layout view;
    view.replace(titles);
    std::vector<uint64_t> queue{titles.front()};
    std::vector<bool> seen(count + 1);
    seen[1] = true;
    for (size_t i = 0; i < queue.size(); ++i) {
        for (Move direction : {Move::Left, Move::Right, Move::Up, Move::Down, Move::PreviousPage, Move::NextPage}) {
            auto next = view.move(queue[i], direction);
            assert(next != queue[i] && next <= titles.size());
            if (next != 0 && !seen[next]) {
                seen[next] = true;
                queue.push_back(next);
            }
        }
    }
    assert(queue.size() == titles.size());
}

int main() {
    search();
    delayedMatch();
    controls();
    for (int size : {1, 2, 5, 6, 10, 14, 15, 16, 17, 29, 30, 31, 181, 299, 300, 301, 317, 409, 700}) {
        reachability(size);
    }
    std::puts("Picker PASS (search, delayed matches, controller navigation and reachability through 700 titles)");
}
