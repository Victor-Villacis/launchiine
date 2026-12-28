#include "gui/Plaza.h"
#include "gui/PlazaWorld.h"
#include <cassert>
#include <cstdio>
using namespace Plaza;
int main() {
    static_assert(sceneFor(World::Automatic, true, 1) == World::Market);
    static_assert(sceneFor(World::Automatic, true, 2) == World::Sky);
    static_assert(sceneFor(World::Automatic, true, 3) == World::Night);
    static_assert(sceneFor(World::Automatic, true, 4) == World::Courtyard);
    static_assert(sceneFor(World::Automatic, false, 1) == World::Courtyard);
    static_assert(sceneFor(World::Market, true, 3) == World::Market);
    static_assert(sceneFor(World::Courtyard, true, 1) == World::Courtyard);
    static_assert(!decoration(World::Courtyard));
    for (auto world : {World::Market, World::Sky, World::Night}) {
        assert(decoration(world));
        const auto first    = placement(world, 0);
        const auto repeated = placement(world, Scene::PERIOD);
        assert(first.x == repeated.x && first.y == repeated.y && first.degrees == repeated.degrees);
        for (uint32_t frame = 0; frame < Scene::PERIOD; ++frame) {
            const auto item = placement(world, frame);
            assert(std::isfinite(item.degrees));
            assert(std::abs(item.x) >= 360 && std::abs(item.x) < 550);
            assert(item.y >= 278 && item.y <= 320);
        }
    }
    for (auto m : {Mode::Off, Mode::Background, Mode::Companion, Mode::Both, Mode::Gallery}) {
        Switcher s;
        assert(s.current(m, false) == m);
        auto right = s.cycle(m, false, true);
        assert(right != m && s.current(m, false) == right);
        assert(s.current(m, true) == m);
        assert(s.cycle(m, true, true) == right);
        s.clear();
        assert(s.current(m, true) == m);
        assert(background(m) == (m == Mode::Both || m == Mode::Background));
        assert(companion(m) == (m == Mode::Both || m == Mode::Companion));
    }
    Switcher s;
    assert(s.cycle(Mode::Off, false, true) == Mode::Companion);
    assert(s.cycle(Mode::Off, false, true) == Mode::Gallery);
    assert(s.cycle(Mode::Off, false, true) == Mode::Off);
    assert(s.cycle(Mode::Both, false, false) == Mode::Background);
    assert(s.cycle(Mode::Both, false, false) == Mode::Gallery);
    assert(s.cycle(Mode::Both, false, false) == Mode::Both);
    assert(s.current(Mode::Gallery, false) == Mode::Gallery);
    Failures failed;
    unsigned attempts = 0;
    auto exhausted = [&]() -> bool {
        ++attempts;
        throw std::bad_alloc();
    };
    assert(!failed.prepare(failed.crowd, exhausted));
    assert(!failed.prepare(failed.crowd, exhausted) && attempts == 1);
    assert(failed.blocks(Mode::Both) && !failed.blocks(Mode::Gallery));
    assert(failed.prepare(failed.gallery, [] { return true; }));
    failed = {};
    failed.courtyard = true;
    assert(failed.blocks(Mode::Both) && failed.blocks(Mode::Companion));
    assert(!failed.blocks(Mode::Background) && !failed.blocks(Mode::Gallery));
    failed.crowd = true;
    assert(failed.blocks(Mode::Background) && !failed.blocks(Mode::Gallery));
    failed         = {};
    failed.caption = true;
    assert(!failed.blocks(Mode::Background) && failed.blocks(Mode::Gallery));
    failed         = {};
    failed.gallery = true;
    assert(!failed.blocks(Mode::Both) && !failed.blocks(Mode::Off) && failed.blocks(Mode::Gallery));
    const std::array<uint64_t, 5> empty{};
    assert(exhibits({}, 0, 1) == empty && exhibits({1, 2}, -1, 1) == empty && exhibits({1, 2}, 0, 2) == empty);
    std::vector<uint64_t> order;
    for (unsigned i = 1; i <= 1000; ++i) {
        order.push_back(i);
        for (auto pos : {0u, i / 2, i - 1}) {
            auto cards = exhibits(order, pos, order[pos]);
            assert(cards[2] == order[pos]);
            std::sort(cards.begin(), cards.end());
            assert(std::count(cards.begin(), cards.end(), 0) == std::max(0, 5 - int(i)));
            for (unsigned j = 0; j < 5; ++j) {
                assert(cards[j] <= i);
                if (j && cards[j]) assert(cards[j] != cards[j - 1]);
            }
        }
    }
    // Per-visitor offsets share the same stride table. Walking back reverses
    // lateral progress and height but preserves footwork and speech timing.
    Scene outward, returning;
    for (unsigned i = 0; i < 360; ++i) returning.advance(0, true, false);
    for (unsigned i = 0; i < 360; ++i) {
        const auto a = outward.sample(featured, 0);
        const auto b = returning.sample(featured, 0);
        assert(std::abs(a.x + b.x - 2 * featured.x) < .001f);
        assert(std::abs(a.y + b.y - 2 * featured.y) < .001f);
        assert(a.step == b.step && a.bounce == b.bounce && a.wave == b.wave && a.speech == b.speech);
        if (i >= 255) assert(a.step == 0 && a.x == featured.x + featured.radius && a.wave >= 3.f);
        outward.advance(0, true, false);
        returning.advance(0, true, false);
    }
    Scene personal;
    for (unsigned i = 0; i < Scene::PERIOD; ++i) {
        personal.advance(0x300 + (i / 120), true, false);
        const auto stage = personal.sample(featured, 0, true);
        const auto side  = personal.sample(margin, 0, true);
        assert(stage.y < -230 && stage.y > -310 && std::abs(stage.x) < 460);
        assert(side.x > 460 && side.x < 540 && std::abs(side.y) < 250);
        if (i % 120 == 6) assert(stage.speech > .95f);
    }
    Scene scene;
    const auto still = scene.sample(square[1], 1);
    for (int i = 0; i < 120; ++i) {
        scene.advance(i, false, false);
        scene.advance(i, true, true);
    }
    assert(scene.ticks() == 0 && scene.sample(square[1], 1).x == still.x);
    unsigned bubbles = 0, waves = 0;
    auto inspect = [&](const auto &paths) {
        for (unsigned i = 0; i < paths.size(); ++i) {
            auto &path = paths[i];
            auto pose  = scene.sample(path, i);
            assert(std::abs(pose.x) <= 600 && std::abs(pose.y) <= 340);
            assert(std::abs(pose.x - path.x) <= path.radius + .01f);
            assert(std::abs(pose.y - path.y) <= path.rise + .01f);
            assert(pose.color < 8 && pose.icon < 5);
            assert(pose.speech >= 0 && pose.speech <= 1);
            bubbles += pose.speech > .8f;
            waves += pose.wave > 10;
        }
    };
    for (unsigned i = 0; i < Scene::PERIOD; i++) {
        inspect(square);
        inspect(promenade);
        scene.advance(i / 120, true, false);
    }
    assert(scene.ticks() == 0 && bubbles && waves);
    assert(scene.sample(square[1], 1).x == still.x);
    std::puts("Plaza PASS for switcher, profile reset, paused motion, sprite bounds and full walk cycles");
}
