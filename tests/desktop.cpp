#include "game/GameList.cpp"
#include "gui/StartupFocus.h"
#include <cassert>

static void restore() {
    using sim::gameId;
    auto text = std::string("00050000fA000001");
    for (const auto *suffix : {"", "\n", "\r\n"}) assert(StartupFocus::parse(text + suffix) == 0x00050000FA000001ULL);
    for (const auto &bad : {text.substr(1), "+" + text.substr(1), " " + text, text + "\r", text + "1", text + "\n\n",
                            text + std::string("\0", 1), "00050000fA00000g" + std::string()}) assert(!StartupFocus::parse(bad));
    assert(StartupFocus::changedBeforeDraw(gameId(1), gameId(2)));
    assert(!StartupFocus::changedBeforeDraw(gameId(1), gameId(1)));
    assert(!StartupFocus::changedBeforeDraw(gameId(0), 0));
    assert(!StartupFocus::changedBeforeDraw(0, gameId(1)));
    StartupFocus focus;
    focus.arm(gameId(4), false);
    assert(focus.pending() == gameId(4));
    focus.cancel();
    assert(!focus.pending());
    focus.arm(gameId(7), true);
    assert(!focus.pending());
}

static void lazy(size_t count) {
    using namespace sim;
    files.clear();
    active = [count] { return Scenario{(int) count, (int) count, 0}; };
    for (int pass = 0; pass < 2; ++pass) {
        ms = counts = 0;
        scanLog.clear();
        GameList list;
        list.deferIcons();
        assert(list.load() == (int) count);
        list.setPaused(true);
        list.pollEvents();
        assert(!list.readyTitleCount() && !list.uploadedIcons());
        list.setPaused(false);
        for (int i = 0; i < 100 && !list.readyTitleCount(); i++) list.pollEvents();
        assert(list.readyTitleCount() == count && list.deferredIcons() == count && !GuiImageData::live);
        const auto last = gameId(count - 1);
        const std::vector<uint64_t> viewport{gameId(0), gameId(1), gameId(2), 0, gameId(2), last};
        list.uploadVisible(last, viewport);
        assert(list.uploadedIcons() == 3 && list.getGameInfo(last)->imageData && !list.getGameInfo(gameId(2))->imageData);
        list.uploadVisible(last, viewport);
        assert(list.uploadedIcons() == 3);
        list.setPaused(true);
        list.pollEvents();
        list.uploadVisible(last, viewport);
        assert(list.uploadedIcons() == 3);
        list.setPaused(false);
        const auto io = writes.size();
        for (int frame = 0; frame < 600; frame++) {
            list.pollEvents();
            list.uploadVisible(last, viewport);
            assert(list.uploadedIcons() == 4 && GuiImageData::live == 4 && list.deferredIcons() == count - 4);
        }
        assert(writes.size() == io);
        list.uploadVisible(gameId(11), viewport);
        assert(list.uploadedIcons() == 5 && list.getGameInfo(gameId(11))->imageData);
        list.uploadVisible(0, {});
        assert(list.uploadedIcons() == 5);
        std::vector<uint64_t> all;
        for (size_t i = 0; i < count; ++i) all.push_back(gameId(i));
        while (list.deferredIcons()) {
            const size_t before = list.deferredIcons();
            list.pollEvents();
            list.uploadVisible(last, all);
            assert(before - list.deferredIcons() == std::min<size_t>(before, 3));
        }
        assert(list.uploadedIcons() == count && (size_t) GuiImageData::live == count);
    }
    assert(GuiImageData::live == 0);
    active = {};
}

int main() {
    restore();
    for (auto count : {300, 500, 1000}) lazy(count);
}
