// Local timing aid. The mock read copies a complete LIC1 file in RAM.
// No SD access, graphics calls, system memory counters or timing thresholds.
#include "game/GameList.cpp"
#include <chrono>
#include <cstdio>
#include <vector>

int main() {
    constexpr int COUNT = 999;
    constexpr size_t SIZE = 18 + 128 * 128 * 4;
    {
        IconCache records;
        Bytes tga(SIZE);
        tga[2] = 2;
        tga[12] = tga[14] = 128;
        tga[16] = 32;
        tga[17] = 40;
        for (int i = 0; i < COUNT; ++i) {
            std::fill(tga.begin() + 18, tga.end(), uint8_t(i));
            records[sim::gameId(i)] = IconBytes(tga);
        }
        saveIconCache(records);
    }
    const auto bytes = sim::files.at(ICON_CACHE_FILE).size();
    if (bytes != 4 + COUNT * (12 + SIZE)) return 1;
    using Clock = std::chrono::steady_clock;
    std::vector<double> samples;
    for (int i = -2; i < 100; ++i) {
        const auto start = Clock::now();
        auto icons = loadIconCache();
        const std::chrono::duration<double> elapsed = Clock::now() - start;
        if (icons.size() != COUNT || elapsed.count() <= 0) return 1;
        for (int id = 0; id < COUNT; ++id) {
            const auto &item = icons.at(sim::gameId(id));
            if (item.size() != SIZE || item.data()[18] != uint8_t(id)) return 1;
        }
        if (i >= 0) samples.push_back(elapsed.count());
    }
    std::sort(samples.begin(), samples.end());
    const double median = (samples[49] + samples[50]) / 2;
    std::printf("%d icons, %zu bytes in memory, %zu output chunks, %zu bytes largest chunk\n",
                COUNT, bytes, FSUtils::chunks, FSUtils::largestChunk);
    std::printf("100 mock reads + parses, median %.3f ms, p95 %.3f ms, logical input %.2f GiB/s\n",
                median * 1000, samples[94] * 1000, bytes / (1024.0 * 1024 * 1024) / median);
}
