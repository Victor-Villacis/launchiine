#include "gui/ShelfLayout.h"
#include "gui/ShelfTargets.h"
#include "menu/MenuActions.h"
#include <cassert>
#include <iostream>
#include <limits>

namespace {
    using namespace ShelfLayout;

    static_assert(COLS == 4 && ROWS == 2 && PAGE == 8);
    static_assert(move(16, 3, Move::Right) == 8);
    static_assert(move(16, 7, Move::Right) == 12);
    static_assert(move(16, 8, Move::Left) == 3);
    static_assert(move(16, 12, Move::Left) == 7);
    static_assert(move(11, 7, Move::Right) == 8);
    static_assert(move(11, 5, Move::NextPage) == 9);
    static_assert(move(14, 7, Move::NextPage) == 13);
    static_assert(move(14, 11, Move::Down) == 13);
    static_assert(move(14, 13, Move::Right) == 13);

    void tiles() {
        using namespace ShelfTargets;
        for (size_t n=0; n<=PAGE; ++n) {
            for (size_t i=0; i<PAGE; ++i) {
                const auto t = at(n, x(i),y(i));
                assert(i<n ? (t.hit==Hit::Tile && t.index==i) : t.hit==Hit::None);
                assert(at(n,x(i)+142,y(i)).hit==Hit::None);
                assert(at(n,x(i),y(i)+106).hit==Hit::None);
            }
        }
        assert(at(8,prev,footer).hit==Hit::Previous && at(7,next,footer).hit==Hit::Next);
        assert(at(0,back,footer).hit==Hit::Back && at(8,action,footer).hit==Hit::Confirm);
        assert(at(0,0,footer).hit==Hit::None);
        MenuActions menu;
        menu.shelf = std::make_shared<Shelf::Page>(10000, 15007, nullptr);
        assert(menu.shelf->focus==9999 && menu.shelf->first()==9992 && menu.shelf->end()==10000);
        int clicked=-1;
        for(int i=0; i<8; ++i) {
            menu.shelf->add(Shelf::Kind::Cartridge,"Name","SD","NES",0,123);
            menu.add("Name",[&,i] { clicked=i; });
        }
        menu.shelf->add(Shelf::Kind::Installed,"Extra","USB","U",0,42);
        int32_t selection = 0;
        auto whole=std::move(menu).page(selection,{});
        assert(whole.size()==8 && whole.shelf && whole.shelf->tiles.size()==8);
        assert(whole.shelf->visible.empty() && !whole.shelf->tiles[0].liveId);
        whole.take(whole.shelf->local())();
        assert(clicked==7);
        Shelf::Page partial(9,8,{});
        partial.add(Shelf::Kind::Installed,"N","USB","U",0,42);
        assert(partial.visible.size()==1 && partial.visible.front()==42 && partial.local()==0);
        Shelf::Page empty(0,9,{});
        assert(empty.first()==0 && empty.end()==0 && empty.local()==0);
    }

    void boundaries() {
        constexpr size_t max = std::numeric_limits<size_t>::max();
        for (auto dir : {Move::Left, Move::Right, Move::Up, Move::Down, Move::PrevPage, Move::NextPage}) {
            assert(move(0, 0, dir) == 0 && move(0, max, dir) == 0);
            assert(move(1, 0, dir) == 0 && move(1, max, dir) == 0);
            assert(move(10, 10, dir) == 9 && move(10, max, dir) == 9);
        }
        // A full-width cursor must never overflow into the first page.
        assert(move(max, max - 1, Move::NextPage) == max - 1);
        assert(move(max, max - 1, Move::Right) == max - 1);
        assert(move(max, max - 4, Move::Down) == max - 1);
        assert(move(max, max - 8, Move::NextPage) == max - 1);
    }

    void allLibraries() {
        // Check all six destinations at every occupied tile. Model the two
        // horizontal rows independently of the production stride arithmetic.
        for (size_t count = 1; count <= 10000; ++count) {
            for (size_t page = 0; page < count; page += 8) {
                const auto next = page + 8;
                for (size_t first : {page, page + 4}) {
                    const auto end     = std::min(first + 4, count);
                    const bool bottom  = first != page;
                    const auto nextRow = bottom && next + 4 < count ? next + 4 : next;
                    for (size_t i = first; i < end; ++i) {
                        const auto column = i - first;
                        const auto left   = column ? i - 1 : page ? first - 5
                                                                  : i;
                        const auto right  = i + 1 < end ? i + 1 : next < count ? nextRow
                                                                               : i;
                        const auto up     = bottom ? page + column : i;
                        const auto down   = bottom || page + 4 >= count ? i : std::min(page + 4 + column, count - 1);
                        const auto prev   = page ? first - 8 + column : i;
                        const auto jump   = next < count ? std::min(nextRow + column, count - 1) : i;
                        assert(move(count, i, Move::Left) == left);
                        assert(move(count, i, Move::Right) == right);
                        assert(move(count, i, Move::Up) == up);
                        assert(move(count, i, Move::Down) == down);
                        assert(move(count, i, Move::PrevPage) == prev);
                        assert(move(count, i, Move::NextPage) == jump);
                    }
                }
            }
        }
    }
} // namespace

int main() {
    tiles();
    boundaries();
    allLibraries();
    std::cout << "Shelf navigation PASS for all positions and moves across 0–10000 entries\n";
}
