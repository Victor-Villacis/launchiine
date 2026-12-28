// Host-only scheduler timings. Use this same source with an older header first
// on the include path to compare the exact workload and order checksums.
#include "game/TitleLoadOrder.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <random>
#include <vector>

namespace {
    constexpr uint64_t base = 0x0005000010000001ULL;
    enum class Focus { Fixed, PerJob, PerPage, NoLayout, Relayout };

    uint64_t drain(const std::vector<uint64_t> &layout, Focus mode) {
        const size_t n = layout.size();
        TitleLoadOrder order;
        for (size_t i = 0; i < n; ++i) order.append(i, base + i);
        if (mode != Focus::NoLayout) order.setLayout(layout);

        uint64_t checksum = 1;
        for (size_t i = 0; i < n; ++i) {
            if (mode == Focus::Relayout && i && i % 64 == 0) order.setLayout(layout);
            const size_t jumps = mode == Focus::PerJob ? i : i / GamePicker::PER_PAGE;
            uint64_t focus = layout[(jumps * 31) % n];
            if (mode == Focus::Fixed) focus = layout.back();
            if (mode == Focus::NoLayout) focus = 0;
            checksum = checksum * 17 + order.take(focus);
        }
        return checksum;
    }
}

int main() {
    using Clock = std::chrono::steady_clock;
    puts("Titles  focus           median us/drain    order checksum");
    for (size_t n : {15, 181, 317, 999, 4096}) {
        std::vector<uint64_t> layout(n);
        std::iota(layout.begin(), layout.end(), base);
        std::mt19937 random(227);
        for (size_t i = n; i > 1; --i) std::swap(layout[i - 1], layout[random() % i]);

        for (auto mode : {Focus::Fixed, Focus::PerJob, Focus::PerPage, Focus::NoLayout, Focus::Relayout}) {
            const char *names[] = {"fixed", "per-job", "per-page", "no-layout", "relayout-64"};
            const auto warmup = drain(layout, mode);
            const int repeat = std::max(1, int(2048 / n));
            std::vector<double> samples;
            for (int sample = 0; sample < 7; ++sample) {
                const auto start = Clock::now();
                for (int i = 0; i < repeat; ++i) {
                    if (drain(layout, mode) != warmup) return 1;
                }
                const std::chrono::duration<double, std::micro> elapsed = Clock::now() - start;
                samples.push_back(elapsed.count() / repeat);
            }
            std::sort(samples.begin(), samples.end());
            std::printf("%6zu  %-12s %14.3f    %016llx\n", n, names[int(mode)], samples[3],
                        static_cast<unsigned long long>(warmup));
        }
    }
}
