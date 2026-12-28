// Use packed records with an odd stride so unaligned field accesses are tested.
#include <cassert>
#include <cstdint>
#include <iostream>
#include <thread>
#include <vector>

struct __attribute__((packed)) MCPTitleListType {
    uint64_t titleId;
    uint16_t titleVersion;
    uint8_t padding = 0;
};
#include "game/UpdateBadges.h"

int main() {
    constexpr uint64_t game        = 0x0005000000000000ULL;
    constexpr uint64_t patch       = 0x0005000E00000000ULL;
    constexpr uint64_t dlc         = 0x0005000C00000000ULL;
    constexpr uint64_t app         = 0x0005000F00000000ULL;
    const MCPTitleListType early[] = {{game + 1, 0}, {patch + 2, 16}, {dlc + 1, 96}, {app + 1, 0}};
    const MCPTitleListType late[]  = {{game + 2, 0}, {patch + 1, 16}, {patch + 1, 4}, {game + 3, 0}};
    const UpdateBadges::Versions cached{{1, 16}, {2, 16}, {3, 32}};

    // The version cache can arrive on either side of a partial USB scan.
    for (bool cacheFirst : {false, true}) {
        UpdateBadges badges;
        if (cacheFirst) badges.publish(cached, 100, Updates::Status::Cached);
        badges.observe(early, 4);
        if (!cacheFirst) badges.publish(cached, 100, Updates::Status::Cached);
        const auto initial = badges.generation();
        auto snapshot      = badges.snapshot();
        assert(snapshot.status == Updates::Status::Cached && snapshot.checkedAt == 100);
        assert(snapshot.available.size() == 1 && snapshot.available[0].titleId == game + 1);
        assert(snapshot.available[0].installed == 0 && snapshot.available[0].latest == 16);
        assert(initial > 0 && badges.hasUpdate(game + 1));
        assert(!badges.hasUpdate(patch + 1) && !badges.hasUpdate(dlc + 1) && !badges.hasUpdate(app + 1));
        assert(!badges.hasUpdate(game + 2) && !badges.hasUpdate(game + 3));

        badges.observe(late, 4);
        assert(badges.generation() == initial + 1 && !badges.hasUpdate(game + 1));
        assert(!badges.hasUpdate(game + 2) && badges.hasUpdate(game + 3));
        badges.observe(early, 4);
        badges.observe(late, 4);
        badges.observe(nullptr, 0);
        badges.publish(cached, 100, Updates::Status::Cached);
        assert(badges.generation() == initial + 1 && !badges.hasUpdate(game + 1));

        badges.publish({{1, 17}, {2, 18}, {3, 32}}, 200, Updates::Status::Online);
        assert(badges.generation() == initial + 2);
        assert(badges.hasUpdate(game + 1) && badges.hasUpdate(game + 2) && badges.hasUpdate(game + 3));
        snapshot = badges.snapshot();
        assert(snapshot.available.size() == 3 && snapshot.available[0].installed == 16);
        assert(snapshot.available[1].titleId == game + 2 && snapshot.available[1].latest == 18);

        // Version changes must be published even when membership is unchanged.
        const MCPTitleListType progress[] = {{patch + 3, 8}};
        badges.observe(progress, 1);
        badges.publish({{1, 17}, {2, 19}, {3, 32}}, 200, Updates::Status::Online);
        assert(badges.generation() == initial + 4);
        snapshot = badges.snapshot();
        assert(snapshot.available[1].latest == 19 && snapshot.available[2].installed == 8);
        assert(badges.begin() && !badges.begin());
        badges.fail();
        snapshot = badges.snapshot();
        assert(snapshot.status == Updates::Status::OfflineCached && snapshot.available.size() == 3);
        badges.reset();
        assert(badges.snapshot().available.empty() && !badges.hasUpdate(game + 1));
    }

    // Late games, repeated version checks and renderer queries can interleave.
    UpdateBadges badges;
    UpdateBadges::Versions available;
    std::vector<MCPTitleListType> titles;
    for (uint32_t i = 1; i <= 700; ++i) {
        available[i] = 10;
        titles.push_back({game + i, 0});
        if (i % 2 == 0) titles.push_back({patch + i, 10});
    }
    std::thread loader([&] {
        for (size_t i = 0; i < titles.size(); i += 15) badges.observe(titles.data() + i, 15);
    });
    std::thread server([&] {
        for (int i = 0; i < 8; ++i) badges.publish(available, 300, Updates::Status::Online);
    });
    for (unsigned i = 1; i <= 700; ++i) {
        (void) badges.generation();
        (void) badges.hasUpdate(game + i);
        for (const auto &row : badges.snapshot().available) assert(row.latest > row.installed);
    }
    loader.join();
    server.join();
    for (unsigned i = 1; i <= 700; ++i) assert(badges.hasUpdate(game + i) == (i % 2 != 0));
    std::cout << "Late USB update badges PASS\n";
}
