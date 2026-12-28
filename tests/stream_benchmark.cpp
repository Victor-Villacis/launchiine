// Feed identical bytes through production code at different chunk widths.
// A reverse search through the entire prefix can punish larger buffers.
#include "game/GameDbMatch.h"
#include <array>
#include <chrono>
#include <cstdio>

int main() {
    using Clock = std::chrono::steady_clock;
    std::string xml;
    constexpr size_t records = 4096;
    for (size_t i = 0; i < records; ++i) {
        if (i % 53 == 0) xml += "<game name=\"Broken\"><id>SKIP01</id>";
        xml += "<game name=\"Test\"><id>" + std::to_string(100000 + i) +
               "</id><locale lang=\"EN\"><title>Case " + std::to_string(i) +
               "</title><synopsis>Streaming metadata</synopsis></locale></game>";
    }
    for (size_t chunk : {4096, 32768, 131072, 524288}) {
        std::array<double, 5> samples{};
        for (auto &sample : samples) {
            size_t read = 0;
            bool valid = true;
            const auto start = Clock::now();
            GameDbMatch::RecordStream stream;
            for (size_t pos = 0; pos < xml.size(); pos += chunk) {
                if (!stream.feed(xml.data() + pos, std::min(chunk, xml.size() - pos),
                                 [&](const auto &, const auto &id) {
                                     valid &= id == std::to_string(100000 + read++);
                                 }, [] { return false; })) return 1;
            }
            if (!valid || read != records || !stream.complete()) return 1;
            sample = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        }
        std::sort(samples.begin(), samples.end());
        std::printf("%zu records, %zu KiB chunks, median %.3f ms\n", records, chunk / 1024, samples[2]);
    }
}
