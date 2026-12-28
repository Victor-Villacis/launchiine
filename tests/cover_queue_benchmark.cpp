// Renderer-side cover work only. Keep disk, timing gates and network out of this comparison.
#include "game/CoverQueue.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>

int main() {
    CoverQueue queue;
    std::vector<std::string> keys;
    auto image = std::make_shared<GameDb::Cover>();
    for (int i = 0; i < 48; ++i) {
        keys.push_back("ABCE" + std::to_string(10 + i));
        queue.publish(keys.back(), image);
    }
    CoverQueue::Image out;
    auto measure = [](const char *label, size_t iterations, auto work) {
        using Clock = std::chrono::steady_clock;
        std::vector<double> samples;
        for (int round = 0; round < 7; ++round) {
            size_t hits = 0;
            auto start  = Clock::now();
            for (size_t i = 0; i < iterations; ++i) hits += work(i);
            auto elapsed = std::chrono::duration<double, std::nano>(Clock::now() - start);
            assert(hits == iterations);
            samples.push_back(elapsed.count() / iterations);
        }
        std::sort(samples.begin(), samples.end());
        std::printf("Covers: %s median %.1f ns/op\n", label, samples[3]);
    };

    // Cycling every entry gives the old scan its best case. The other
    // workloads include re-selection and movement within a visible page.
    measure("select oldest", 200000, [&](size_t i) { return queue.request(keys[i % 48], out).state == GameDb::CoverState::Ready && out == image; });
    measure("select page", 200000, [&](size_t i) { return queue.request(keys[i % 15], out).state == GameDb::CoverState::Ready && out == image; });
    measure("reselect", 200000, [&](size_t) { return queue.request(keys[0], out).state == GameDb::CoverState::Ready && out == image; });
    measure("peek", 200000, [&](size_t i) { return queue.peek(keys[i % 48]) == image; });
    measure("miss", 200000, [&](size_t) { return !queue.peek("NOKE01"); });
    keys.resize(45);
    measure("45-cover page window", 5000, [&](size_t) {
        queue.prefetch(keys);
        return queue.takeNext().empty();
    });
}
