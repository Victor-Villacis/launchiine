#include "game/GameList.cpp"
#include <chrono>
#include <iostream>
#include <thread>

// Exercise production ownership with two real host threads and an intentionally
// lagging render loop. Only the loader worker touches virtual time or MCP calls.
static void exercise(bool warm) {
    using namespace std::chrono_literals;
    sim::ms = 0;
    sim::scanLog.clear();
    sim::writes.clear();
    sim::active = []() {
        if (sim::ms < 4000) return Scenario{340, 380, 16, false};
        if (sim::ms < 30000) return Scenario{409, 508, 16, true};
        if (sim::ms < 60000) return Scenario{340, 380, 16, false};
        return Scenario{409, 508, 16, true};
    };
    std::atomic<bool> firstObserved{false}, finished{false};
    GameList list;
    std::map<uint64_t, gameInfo *> seen;
    int ret = -1, events = 0;
    auto mainId              = std::this_thread::get_id();
    list.titleListChanged.fn = [&](GameList *l) {
        assert(std::this_thread::get_id() == mainId);
        std::vector<uint64_t> order;
        for (auto *item : l->snapshot()) {
            if (auto it = seen.find(item->titleId); it != seen.end()) assert(it->second == item);
            seen[item->titleId] = item;
            order.push_back(item->titleId);
        }
        assert(seen.size() == order.size());
        if (!firstObserved) assert(seen.size() == 340);
        std::reverse(order.begin(), order.end());
        l->setDisplayOrder(order);
        l->setFocusTitle(order.at(0));
        ++events;
        firstObserved = true;
    };
    list.titleUpdated.fn = [&](gameInfo *info) {
        assert(std::this_thread::get_id() == mainId);
        assert(list.getGameInfo(info->titleId) == info);
    };
    sim::step = [&]() {
        // Wait only for the first publication. Later updates race UI processing.
        if (sim::ms >= 12 && !firstObserved) {
            for (int i = 0; i < 10000 && !firstObserved; ++i) std::this_thread::sleep_for(10us);
            assert(firstObserved);
        }
        std::this_thread::yield();
    };
    std::thread worker([&]() {ret=list.load();finished=true; });
    size_t ready = 0, frames = 0;
    UsbStatus previous;
    auto pump = [&]() {
        auto usb = list.usbStatus();
        assert(usb.scans >= previous.scans && usb.successfulScans == usb.scans);
        assert(usb.seenGames >= previous.seenGames && usb.latestGames <= usb.seenGames);
        previous = usb;
        list.pollEvents();
        assert(list.readyTitleCount() >= ready);
        ready = list.readyTitleCount();
        assert(ready <= seen.size());
        for (auto &[id, ptr] : seen) {
            assert(ptr->titleId == id);
            if (ready == 409) assert(ptr->name == sim::gameName(id) && ptr->imageData);
        }
        ++frames;
        if (frames % 8 == 0) list.setFocusTitle(sim::gameId(frames % 300));
    };
    while (!finished) {
        pump();
        std::this_thread::sleep_for(40us);
    }
    worker.join();
    for (int i = 0; i < 200 && ready < 409; ++i) pump();
    assert(sim::opens == 0 && ret == 409 && seen.size() == 409 && ready == 409);
    assert(loadNameCache().size() == 409 && loadIconCache().size() == 409);
    assert(sim::scanLog.size() == 11);
    const auto usb = list.usbStatus();
    assert(usb.finished && usb.scans == 11 && usb.latestGames == 387 && usb.seenGames == 387);
    std::cout << (warm ? "warm" : "cold") << " threaded visible=" << seen.size() << " ready=" << ready
              << " listEvents=" << events << " frames=" << frames << " final=" << ret << std::endl;
    sim::step   = {};
    sim::active = {};
}
int main() {
    exercise(false);
    assert(GuiImageData::live == 0);
    for (int i = 0; i < 4; i++) exercise(true);
    assert(GuiImageData::live == 0);
    std::cout << "Threaded PASS" << std::endl;
}
