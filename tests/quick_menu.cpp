#include "gui/PageDots.h"
#include "menu/QuickMenu.h"
#include <cassert>
#include <iostream>
#include <numeric>

int main() {
    using namespace QuickMenu;
    using HintTargets::Action;

    assert(next(next(next(Hints::Off))) == Hints::Off);
    assert(next(Hints::Auto) == Hints::Always && next(Hints::Always) == Hints::Off);
    assert(newTouch(true,true,false));
    assert(!newTouch(true,false,false));
    assert(!newTouch(true,true,true));
    assert(!newTouch(false,true,false));
    HintTimer timer;
    for (int i = 0; i < 240; ++i) {
        assert(timer.alpha(Hints::Off, true) == 0);
        assert(timer.alpha(Hints::Always, true) == 255);
        assert(timer.alpha(Hints::Auto, false) == 255);
        assert(timer.alpha(Hints::Auto, true) > 0);
        if (i > 222) assert(timer.alpha(Hints::Auto, true) < 255);
        timer.advance(false);
    }
    assert(timer.alpha(Hints::Auto, true) == 0 && timer.alpha(Hints::Auto, false) == 0);
    assert(timer.alpha(Hints::Always, true) == 255);
    timer.advance(true);
    assert(timer.alpha(Hints::Auto, true) == 255);

    for (bool remote : {false, true}) {
        const auto row = HintTargets::layout(remote);
        const VisibleHints frame{42,remote,true,33};
        assert(frame.currentGrid(true,33));
        assert(!frame.currentGrid(true,34));
        assert(!frame.currentGrid(false,33));
        for (int i = 0; i < row.count; ++i) {
            int x = row.center(i), y = HintTargets::Y;
            assert(frame.hit(x,y,42,true) == row.actions[i]);
            assert(frame.hit(x,y,43,true) == Action::None);
            assert(frame.hit(x,y,42,false) == Action::None);
            assert(frame.hit(x+HintTargets::HALF_WIDTH+1,y,42,true) == Action::None);
            assert(frame.hit(x,y+HintTargets::HALF_HEIGHT+1,42,true) == Action::None);
            assert(VisibleHints{}.hit(x,y,0,false) == Action::None);
        }
    }
    assert(HintTargets::hit(222,-294,false) == Action::Quick);
    assert(HintTargets::hit(0,-294,true) == Action::Pages);
    assert(HintTargets::hit(148,-294,true) == Action::Menu);
    assert(HintTargets::hit(-74,-294,false) == Action::Search);

    assert(libraryVisible(QuickSettings::Layout::Classic, 0, false));
    assert(!libraryVisible(QuickSettings::Layout::Classic, 0, true));
    for (int x : {HintTargets::LIBRARY_X - HintTargets::HALF_WIDTH, HintTargets::LIBRARY_X + HintTargets::HALF_WIDTH}) {
        assert(HintTargets::libraryHit(x, HintTargets::Y));
        assert(!HintTargets::libraryHit(x, HintTargets::Y + HintTargets::HALF_HEIGHT + 1));
        assert(!HintTargets::libraryHit(x, HintTargets::Y - HintTargets::HALF_HEIGHT - 1));
        for (bool remote : {false, true}) assert(HintTargets::hit(x, HintTargets::Y, remote) == Action::None);
    }
    assert(!HintTargets::libraryHit(HintTargets::LIBRARY_X - HintTargets::HALF_WIDTH - 1, HintTargets::Y));
    assert(!HintTargets::libraryHit(HintTargets::LIBRARY_X + HintTargets::HALF_WIDTH + 1, HintTargets::Y));

    assert(pages(0) == 0 && pages(15) == 1 && pages(16) == 2 && pages(300) == 20 && pages(301) == 21);
    for (size_t n : {0,1,14,15,16,89,90,91,180,181,300,301,690,1100,1999}) {
        std::vector<uint64_t> ids(n);
        std::iota(ids.begin(),ids.end(),uint64_t{1});
        const auto count = pages(n);
        const PageDots dots(count,1280);
        if (count < 2) assert(dots.hit(0,334) == -1);
        assert(dots.hit(-550,334) == -1 && dots.hit(550,334) == -1);
        for (size_t i = 0; i < count; ++i) {
            const int px = std::lround(dots.x(i));
            if (count > 1) assert(dots.hit(px,334) == int(i));
            assert(dots.hit(px,311) == -1);
            const auto id = ids.at(i*GamePicker::PER_PAGE);
            assert(current(ids,id) == i);
            assert(target(ids,ids,i) == id);
            auto changed = ids;
            changed.insert(changed.begin(),999999);
            assert(target(ids,changed,i) == 0);
            changed = ids;
            changed.push_back(999999);
            assert(target(ids,changed,i) == id);
        }
        assert(target(ids,ids,count) == 0 && target(ids,ids,SIZE_MAX) == 0);
        assert(target(ids,{},0) == 0);
        assert(current(ids,9999999) == 0);
    }
    QuickSettings::State prefs;
    prefs.favorites = {0x0005000011223344ULL};
    assert(favorite(prefs,0x0005000011223344ULL) && !favorite(prefs,1));
    assert(eligible(0x0005000011223344ULL) && eligible(0x0005000211223344ULL) && eligible(0x0005000f11223344ULL));
    assert(!eligible(0) && !eligible(0x0005001011223344ULL) && !eligible(0x0005000c11223344ULL));
    std::cout << "Quick menu PASS (hints, touch, stale layouts, 0-1999 titles, page jumps)\n";
}
