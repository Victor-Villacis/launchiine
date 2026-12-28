// Exercise the render-thread catalog with the production title loader. Keep
// the network worker behind its normal API so we can observe each submission.
#include "game/GameList.cpp"
#include "menu/TitleCatalog.cpp"

namespace {
    using Games = std::vector<std::pair<std::string, std::string>>;
    std::vector<Games> submissions;
    std::vector<std::vector<std::string>> windows;
    bool forced = false;
} // namespace

namespace GameDb {
    std::string idFromProductCode(const std::string &code) {
        // All simulated games use the same base code. The worker and actual
        // product code parser are tested separately in catalog.cpp.
        return code.empty() ? "" : "GAME00";
    }
    void submit(const Games &games, bool force) {
        forced = force;
        submissions.push_back(games);
    }
    void prefetchCovers(const std::vector<std::string> &keys) {
        windows.push_back(keys);
    }
    bool hasInfo(const std::string &key) {
        return key == "GAME00";
    }
} // namespace GameDb

// A name can become readable after DETAILS_READY and just before another
// scan. It must reach the catalog even while the next batch is still loading.
static void retryDuringDiscovery() {
    using namespace sim;
    filesAvailableAt = 1500;
    active           = [] { return ms < 4000 ? Scenario{1, 1, 0} : Scenario{100, 100, 0}; };
    GameList list;
    TitleCatalog catalog;
    bool refreshed = false;
    step           = [&] {
        list.pollEvents();
        catalog.sync(list);
        if (catalog.keyFor(gameId(0)) == "GAME00" && list.size() == 100 && list.readyTitleCount() == 1) {
            refreshed = true;
        }
    };
    list.load();
    step = {};
    list.pollEvents();
    catalog.sync(list);
    assert(refreshed && submissions.size() == 2);
    assert(submissions.front().size() == 1 && submissions.back().size() == 100);
    assert(catalog.size() == 100);
    submissions.clear();
    files.clear();
    ms = filesAvailableAt = 0;
}

int main() {
    retryDuringDiscovery();
    using namespace sim;
    assert(titleIdText(0x0123456789abcdefULL) == "0123456789ABCDEF");
    assert(isCatalogTitleId(gameId(0)));
    assert(isCatalogTitleId(0x0005000212345678ULL));  // demo
    assert(!isCatalogTitleId(0x0005000E12345678ULL)); // update
    assert(!isCatalogTitleId(0x0005001012345678ULL)); // system
    assert(!isCatalogTitleId(hbId(0)));

    GameList list;
    TitleCatalog catalog;
    assert(!catalog.sync(list));
    assert(catalog.keyRevision() == 0);
    assert(submissions.empty());
    active     = [] { return ms < 4000 ? Scenario{2, 2, 1} : Scenario{33, 35, 1}; };
    auto frame = [&] {
        list.pollEvents();
        catalog.sync(list);
    };
    step = frame;
    list.load();
    step = {};
    frame();
    assert(submissions.size() == 2 && !forced);
    assert(submissions.front().size() == 1 && submissions.front()[0].first == "GAME00");
    assert(catalog.size() == 32 && submissions.back().size() == 32);
    assert(catalog.matched() == 0 && catalog.keyFor(hbId(0)).empty());
    assert(catalog.keyFor(gameId(0)) == "T0005000010000000");
    assert(catalog.keyFor(gameId(1)) == "T0005000010000001");
    assert(submissions.back()[0].second == list.getGameInfo(gameId(0))->longName);

    std::vector<uint64_t> order;
    for (int i = 0; i < 32; ++i) order.push_back(gameId(i));
    catalog.setDisplayOrder(order);
    catalog.prefetch(0);
    catalog.prefetch(14);
    assert(windows.size() == 1 && windows.back().size() == 30);
    catalog.prefetch(15);
    assert(windows.size() == 2 && windows.back().size() == 32);
    assert(windows.back()[0] == catalog.keyFor(gameId(15)));
    assert(windows.back()[15] == catalog.keyFor(gameId(30)));
    assert(windows.back()[17] == catalog.keyFor(gameId(0)));
    catalog.prefetch(31);
    assert(windows.back().size() == 17);
    catalog.setDisplayOrder({gameId(31), hbId(0), gameId(18)});
    catalog.prefetch(0);
    assert(windows.back() == std::vector<std::string>({catalog.keyFor(gameId(31)), catalog.keyFor(gameId(18))}));

    auto revision = catalog.keyRevision();
    auto *unreadable = list.getGameInfo(gameId(18));
    unreadable->name = "<unknown>";
    unreadable->longName.clear();
    assert(catalog.sync(list, true));
    assert(!catalog.sync(list));
    assert(catalog.keyRevision() == revision + 1);
    assert(forced && catalog.size() == 31 && catalog.keyFor(gameId(18)).empty());
    catalog.prefetch(0);
    assert(windows.size() == 5 && windows.back().size() == 1);
    catalog.setDisplayOrder({});
    catalog.prefetch(0);
    assert(windows.back().empty());

    // A sort, shortened search or empty result invalidates the last page,
    // even if its slot and page number agree with the previous layout.
    catalog.setDisplayOrder(order);
    catalog.prefetch(-1);
    assert(windows.back().front() == catalog.keyFor(gameId(0)));
    const auto initial = windows.size();
    catalog.prefetch(INT32_MAX);
    assert(windows.size() == initial);
    std::reverse(order.begin(), order.end());
    catalog.setDisplayOrder(order);
    catalog.prefetch(0);
    assert(windows.size() == initial + 1 && windows.back().front() == catalog.keyFor(gameId(31)));
    catalog.prefetch(30);
    assert(windows.back().front() == catalog.keyFor(gameId(1)));
    catalog.prefetch(32);
    assert(windows.back().front() == catalog.keyFor(gameId(31)));

    // A missing product with a known short name still gets an independent key.
    unreadable->productCode.clear();
    unreadable->name = "Restored";
    assert(catalog.sync(list, true));
    assert(!catalog.sync(list));
    assert(catalog.keyFor(gameId(18)) == "T0005000010000012");
    assert(std::find(submissions.back().begin(), submissions.back().end(), std::make_pair(catalog.keyFor(gameId(18)), unreadable->name)) != submissions.back().end());
    std::cout << "Title catalog PASS (delayed duplicates, lookup keys, forced refresh and page order)\n";
}
