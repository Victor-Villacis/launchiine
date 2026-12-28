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
    constexpr uint64_t game   = 0x0005000000000000ULL;
    constexpr uint64_t patch  = 0x0005000E00000000ULL;
    constexpr uint64_t dlc    = 0x0005000C00000000ULL;
    constexpr uint64_t app    = 0x0005000F00000000ULL;
    const MCPTitleListType early[] = {{game + 1, 0}, {patch + 2, 16}, {dlc + 1, 96}, {app + 1, 0}};
    const MCPTitleListType late[]  = {{game + 2, 0}, {patch + 1, 16}, {patch + 1, 4}, {game + 3, 0}};
    const UpdateBadges::Versions cached{{1, 16}, {2, 16}, {3, 32}};

    // The version cache can arrive on either side of a partial USB scan.
    for (bool cacheFirst : {false, true}) {
        UpdateBadges badges;
        if (cacheFirst) badges.publish(cached);
        badges.observe(early, 4);
        if (!cacheFirst) badges.publish(cached);
        assert(badges.generation() == 1 && badges.hasUpdate(game + 1));
        assert(!badges.hasUpdate(patch + 1) && !badges.hasUpdate(dlc + 1) && !badges.hasUpdate(app + 1));
        assert(!badges.hasUpdate(game + 2) && !badges.hasUpdate(game + 3));

        badges.observe(late, 4);
        assert(badges.generation() == 2 && !badges.hasUpdate(game + 1));
        assert(!badges.hasUpdate(game + 2) && badges.hasUpdate(game + 3));
        badges.observe(early, 4);
        badges.observe(late, 4);
        badges.observe(nullptr, 0);
        badges.publish(cached);
        assert(badges.generation() == 2 && !badges.hasUpdate(game + 1));

        badges.publish({{1, 17}, {2, 18}, {3, 32}});
        assert(badges.generation() == 3);
        assert(badges.hasUpdate(game + 1) && badges.hasUpdate(game + 2) && badges.hasUpdate(game + 3));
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
        for (int i = 0; i < 8; ++i) badges.publish(available);
    });
    for (unsigned i = 1; i <= 700; ++i) {
        (void) badges.generation();
        (void) badges.hasUpdate(game + i);
    }
    loader.join();
    server.join();
    for (unsigned i = 1; i <= 700; ++i) assert(badges.hasUpdate(game + i) == (i % 2 != 0));
    std::cout << "Late USB update badges PASS\n";
}
