// Synthetic GameTDB matching only. Both paths use the same pre-tokenized
// records. Timings include index construction but exclude I/O and XML parsing.
#include "game/GameDbMatch.h"

#include <chrono>
#include <cstdio>
#include <tuple>

namespace {
    using namespace GameDbMatch;
    struct Title {
        std::vector<std::string> words;
    };
    using Titles = std::vector<Title>;
    using Hit = std::tuple<size_t, size_t, float>;
    struct Result {
        std::vector<Hit> hits;
        size_t calls = 0;
        double ms = 0;
    };

    Result run(const Titles &wanted, const Titles &catalog, bool indexed) {
        using Clock = std::chrono::steady_clock;
        Result result;
        auto start = Clock::now();
        const Titles empty;
        NameIndex index(indexed ? wanted : empty);
        for (size_t row = 0; row < catalog.size(); ++row) {
            const auto &words = catalog[row].words;
            auto consider = [&](size_t i) {
                ++result.calls;
                float score = nameScore(wanted[i].words, words);
                if (score >= 0.75f) result.hits.emplace_back(i, row, score);
            };
            if (indexed) {
                index.candidates(words, consider);
            } else {
                for (size_t i = 0; i < wanted.size(); ++i) consider(i);
            }
        }
        result.ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        std::sort(result.hits.begin(), result.hits.end());
        return result;
    }
} // namespace

int main() {
    Titles catalog, installed;
    // Repeated franchise words, colliding subtitles, sequels, extra prefixes.
    for (size_t i = 0; i < 4096; ++i) {
        auto name = "Series" + std::to_string(i % 47) + " Sky Island" + std::to_string(i % 457);
        installed.push_back({matchWords(name + " " + std::to_string(i % 5))});
        auto sequel = std::to_string((i + (i % 7 == 0)) % 5);
        catalog.push_back({matchWords((i % 3 ? "" : "World Tour ") + name + " " + sequel)});
    }

    for (size_t count : {7, 8, 32, 180, 317, 999, 4096}) {
        Titles wanted(installed.begin(), installed.begin() + count);
        std::vector<double> scan, indexed;
        size_t calls = 0;
        for (int repeat = 0; repeat < 3; ++repeat) {
            auto before = run(wanted, catalog, false);
            auto after = run(wanted, catalog, true);
            if (before.hits.empty() || before.hits != after.hits || after.calls > before.calls) return 1;
            calls = after.calls;
            scan.push_back(before.ms);
            indexed.push_back(after.ms);
        }
        std::sort(scan.begin(), scan.end());
        std::sort(indexed.begin(), indexed.end());
        std::printf("%zu titles x %zu records, identical passing pairs and scores, %zu -> %zu calls, median %.3f -> %.3f ms\n",
                    count, catalog.size(), count * catalog.size(), calls, scan[1], indexed[1]);
    }
}
