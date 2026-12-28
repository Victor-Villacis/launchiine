// Deterministic, single-threaded scheduler. The real loader, event queue, metadata
// cache parser and writer are compiled in. OS, MCP, ACP, SD and graphics are simulated.
#include "game/GameList.cpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
    using namespace sim;
    struct Result {
        int count = 0, names = 0, icons = 0, initial = -1, callCount = 0;
        int64_t firstFull = -1, elapsed = 0, stopAt = -1;
        bool fullCachePreserved = true;
    };
    struct Boot {
        std::string label;
        Scenario first;
        Scenario last;
        int64_t readyAt   = 4000;
        int64_t cancelAt  = -1;
        bool failFirst    = false;
        bool seedCache    = false;
        bool pause        = false;
        int64_t regressAt = -1;
        int64_t recoverAt = -1;
    };
    void check(bool pass, const std::string &what) {
        if (!pass) throw std::runtime_error(what + " at " + std::to_string(ms) + "ms");
    }
    // The worker should follow a moving selection, including a filtered view
    // that no longer shows every job. Change the view during a metadata read.
    void verifyPagePriority() {
        ms = 0;
        files.clear();
        scanLog.clear();
        acps = counts = 0;
        active = [] { return Scenario{49, 49, 0}; };
        GameList loader;
        std::vector<uint64_t> order, shown;
        for (int i = 0; i < 49; ++i) order.push_back(gameId(i));
        loader.setDisplayOrder(order);
        loader.titleUpdated.fn = [&](gameInfo *item) { shown.push_back(item->titleId); };
        step = [&] {
            loader.pollEvents();
            if (acps == 1) {
                loader.setFocusTitle(gameId(47));
                loader.setDisplayOrder({gameId(47), gameId(48), gameId(46)});
            } else if (acps == 4) {
                loader.setFocusTitle(gameId(31));
                loader.setDisplayOrder(order);
            }
        };
        check(loader.load(gameId(19)) == 49, "wrong priority run count");
        step = {};
        active = {};
        loader.pollEvents();
        std::vector<uint64_t> expected{gameId(15), gameId(47), gameId(48), gameId(46)};
        for (int i = 30; i <= 45; ++i) expected.push_back(gameId(i));
        for (int i = 16; i < 30; ++i) expected.push_back(gameId(i));
        for (int i = 0; i < 15; ++i) expected.push_back(gameId(i));
        check(shown == expected, "loader lost focus order or duplicated a job on reorder");
    }

    // A fully loaded worker can be several frames ahead of texture creation.
    // The readiness marker must not overtake a paused or backlogged frame.
    void verifyRenderBacklog() {
        ms = counts = 0;
        files.clear();
        scanLog.clear();
        active = [] { return Scenario{8, 8, 0}; };
        GameList loader;
        check(loader.load() == 8, "missing backlog entries");
        active = {};
        loader.setPaused(true);
        loader.pollEvents();
        check(loader.readyTitleCount() == 0 && GuiImageData::live == 0, "created textures while paused");
        loader.setPaused(false);
        for (int expected : {3, 6, 8}) {
            loader.pollEvents();
            check(GuiImageData::live == expected, "texture frame budget violated");
            check(loader.readyTitleCount() == (expected == 8 ? 8u : 0u), "ready marker out of sequence");
        }
        auto items = loader.snapshot();
        check(items.size() == 8 && items[0] == loader.getGameInfo(gameId(0)), "unstable snapshot address");
        items.clear();
        check(loader.size() == 8, "snapshot exposed mutable membership");
    }

    size_t observed = 0;
    Result run(const Boot &b) {
        Result result;
        ms     = 0;
        counts = lists = acps = icons = 0;
        scanLog.clear();
        writes.clear();
        badOpen = badCount = badList = b.failFirst ? 1 : 0;
        if (!b.seedCache) files.clear();
        const auto seed = files;
        active          = [&]() {
            if (b.regressAt >= 0 && ms >= b.regressAt && ms < b.recoverAt) return b.first;
            return ms < b.readyAt ? b.first : b.last;
        };
        GameList loader;
        gameInfo probe{};
        assert(!*storageLabel(probe));
        std::memcpy(probe.mcpInfo.indexedDevice, "usb", 3);
        assert(isUsbTitle(probe) && std::strcmp(storageLabel(probe), "USB") == 0);
        probe.titleId = sim::hbId(0);
        assert(!isUsbTitle(probe) && std::strcmp(storageLabel(probe), "SD") == 0);
        observed = 0;
        loader.observeTitles = [](const MCPTitleListType *records, size_t count) {
            assert(opens == 0);
            assert((records || !count) && count == static_cast<size_t>(scanLog.back().second.raw));
            ++observed;
        };
        std::map<uint64_t, gameInfo *> pointers;
        std::vector<int> visible;
        auto observe = [&](GameList *list) {
            std::vector<uint64_t> order;
            std::set<uint64_t> seen;
            for (auto *item : list->snapshot()) {
                check(item != nullptr, "null item");
                check(seen.insert(item->titleId).second, "duplicate visible title ID");
                check(item->appType == MCP_APP_TYPE_GAME || item->appType == MCP_APP_TYPE_GAME_WII, "update/DLC leaked into menu");
                if (pointers.count(item->titleId)) check(pointers[item->titleId] == item, "pointer replaced");
                pointers[item->titleId] = item;
                order.push_back(item->titleId);
            }
            check(pointers.size() == seen.size(), "list unexpectedly shrank");
            if (visible.empty() || visible.back() != list->size()) visible.push_back(list->size());
            if (result.initial < 0) result.initial = list->size();
            if (result.firstFull < 0 && list->size() == b.last.menu) result.firstFull = ms;
            loader.setDisplayOrder(order);
        };
        loader.titleListChanged.fn = observe;
        loader.titleAdded.fn       = [&](gameInfo *) { observe(&loader); };
        loader.titleUpdated.fn     = [&](gameInfo *g) {
            check(loader.getGameInfo(g->titleId) == g, "stale pointer in metadata event");
        };
        bool paused        = false;
        int64_t renderedAt = -16;
        step               = [&]() {
            if (b.pause && ms >= 500 && !paused) {
                paused = true;
                loader.setPaused(true);
            }
            if (b.cancelAt >= 0 && ms >= b.cancelAt && result.stopAt < 0) {
                result.stopAt = ms;
                loader.stopLoading();
            }
            // No more than one poll per virtual 16 ms frame and at most a
            // few catch-up polls during an emulated 130 ms blocking ACP call.
            while (ms - renderedAt >= 16) {
                renderedAt += 16;
                loader.pollEvents();
            }
        };
        const int ret = loader.load();
        step          = {};
        active        = {};
        for (int i = 0; i < 400; ++i) loader.pollEvents();
        check(observed == scanLog.size(), "missing update snapshot");
        result.count      = loader.size();
        result.elapsed    = ms;
        result.callCount  = lists;
        const auto cacheN = loadNameCache();
        const auto cacheI = loadIconCache();
        result.names      = cacheN.size();
        result.icons      = cacheI.size();
        if (b.seedCache) {
            for (const auto &[path, old] : seed) {
                auto now = files.find(path);
                if (now == files.end() || now->second.size() < old.size()) result.fullCachePreserved = false;
                for (const auto &[k, sz] : writes)
                    if (path == k && sz < old.size()) result.fullCachePreserved = false;
            }
        }
        std::cout << b.label << " events=";
        for (int n : visible) std::cout << n << ",";
        std::cout << " result=" << result.count << " return=" << ret
                  << " firstFullMs=" << result.firstFull << " cache=" << result.names << "/" << result.icons
                  << " cacheShrank=" << (!result.fullCachePreserved)
                  << " lists=" << lists << " counts=" << counts << " ACP=" << acps << " icons=" << icons << " ms=" << ms << std::endl;
        check(opens == 0, "MCP handle left open");
        if (b.cancelAt < 0) {
            check(pointers.size() == size_t(loader.size()), "menu update event incomplete");
            check(loader.readyTitleCount() == size_t(loader.size()), "not all titles declared ready after processing");
            check(ret == loader.size(), "load() returned stale initial count");
            for (auto *item : loader.snapshot()) {
                check(item->name == gameName(item->titleId), "missing title name");
                check(item->imageData != nullptr, "missing icon");
                check(cacheN.count(item->titleId) && cacheI.count(item->titleId), "missing entry in generated cache");
            }
            if (loader.size() != 0) {
                auto *pick = loader.getGameInfo(gameId(2));
                check(pick && pick->gamePath.find("mlc01") != std::string::npos, "first duplicate changed path");
            }
        }
        return result;
    }
    void verify(const Boot &boot) {
        auto r = run(boot);
        check(GuiImageData::live == 0, "image leak");
        if (boot.cancelAt >= 0) {
            check(r.stopAt >= 0 && r.elapsed - r.stopAt <= 175 && r.stopAt - boot.cancelAt <= 175, "loader did not stop promptly");
            return;
        }
        check(r.count == boot.last.menu, "incomplete enumeration");
        check(r.names == r.count && r.icons == r.count, "cache size mismatch");
        check(r.fullCachePreserved, "warm cache truncated");
        check(r.count == 0 || r.firstFull >= 0, "missing GUI notification");
        if (boot.label == "warm-issue-4" || boot.label == "cold-issue-4") {
            check(r.initial == 340, "expected a visible first snapshot of 340");
            check(r.firstFull >= 4000 && r.firstFull <= 9000, "new titles delayed behind full background refresh");
        }
        check(r.callCount <= 12, "unexpected polling burst");
    }
} // namespace

int main() {
    Scenario shortLog{340, 380, 16};
    Scenario fullLog{409, 508, 16};
    try {
        verifyPagePriority();
        verifyRenderBacklog();
        verify({"seed", fullLog, fullLog, 0});
        Boot warm{"warm-issue-4", shortLog, fullLog, 4000, -1, false, true};
        verify(warm);
        check(sim::writes.empty(), "unchanged warm boot wrote cache data");
        auto partial = run({"persistent-partial", shortLog, shortLog, 0, -1, false, true});
        check(partial.count == 340 && partial.names == 409 && partial.icons == 409 && partial.fullCachePreserved, "partial boot must retain full caches but hide unavailable titles");
        sim::filesAvailableAt = 14000;
        verify({"metadata-not-ready", {20, 30, 0}, {20, 30, 0}});
        sim::filesAvailableAt = 0;
        verify({"cold-issue-4", shortLog, fullLog});
        verify({"same-count", {200, 508, 16}, fullLog});
        verify({"empty-then-full", {0, 0, 0}, fullLog});
        verify({"open-count-list-errors", {0, 0, 0}, fullLog, 4000, -1, true});
        verify({"duplicated-device-id", {7, 15, 0}, {181, 243, 0, true}});
        verify({"boundary-301", {300, 341, 0}, {301, 342, 0}});
        verify({"317-games", {7, 15, 0}, {317, 382, 0, true}});
        verify({"700-games", {7, 15, 0}, {700, 821, 0, true}});
        verify({"retry-at-90s", {7, 15, 0}, {43, 61, 0}, 90000});
        verify({"last-probe", {7, 15, 0}, {315, 374, 0}, 179999});
        verify({"temporary-regression", {7, 15, 0}, {65, 74, 0}, 0, -1, false, false, false, 2000, 60000});
        verify({"empty-forever", {0, 0, 0}, {0, 0, 0}, 0});
        verify({"no-usb", {7, 15, 0}, {7, 15, 0}, 0});
        verify({"cancel-while-loading", shortLog, fullLog, 4000, 600});
        verify({"cancel-while-paused", shortLog, fullLog, 4000, 1200, false, false, true});
        verify({"cancel-during-poll-wait", {3, 3, 0}, fullLog, 4000, 1100});
        std::cout << "PASS" << std::endl;
    } catch (const std::exception &e) {
        std::cerr << "FAILED: " << e.what() << std::endl;
        return 1;
    }
}
