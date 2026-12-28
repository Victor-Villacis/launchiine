// Host-only medians. To measure the previous implementation compile with
// -DLEGACY_PICKER and place its src/ before this checkout on the include path.
// Keep identical title IDs, name collisions, scores and menu movements.
#include "gui/GamePicker.h"
#include "gui/PickerIndex.h"
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <unordered_map>

namespace {
    using namespace GamePicker;
    volatile uint64_t sink = 0;

    template<class Action>
    double measure(int count, Action action) {
        using Clock = std::chrono::steady_clock;
        std::array<double, 9> samples;
        for (auto &sample : samples) {
            const auto start = Clock::now();
            for (int i = 0; i < count; ++i) sink += action(i);
            const std::chrono::duration<double, std::micro> elapsed = Clock::now() - start;
            sample                                                  = elapsed.count() / count;
        }
        std::sort(samples.begin(), samples.end());
        return samples[samples.size() / 2];
    }

    struct Info {
        std::string name, alias, tags, code;
        Rank rank = Rank::None;
    };

    void bench(int n) {
        std::mt19937 random(123);
        constexpr uint64_t first  = 0x0005000010000000ULL;
        constexpr uint64_t folder = Folders::USER_FOLDER_BASE + 42;
        const int reps            = std::max(8, 120000 / n);
        std::vector<Info> items(n);
#ifdef LEGACY_PICKER
        std::map<uint64_t, Info *> data;
#else
        std::unordered_map<uint64_t, Info *> data;
#endif
        for (int i = 0; i < n; ++i) {
            auto &item = items[i];
            item.name  = normalizeForSearch("Game " + std::to_string(random() % (n * 2)));
            item.alias = i % 6 ? "" : " game ";
            item.tags  = " usb wiiu ";
            if (i % 43 == 0) item.code = "WUP-P-GAME";
            data.emplace(first + i * 256, &item);
        }

        Index index;
        auto rebuild = [&](int) {
            std::vector<Index::Entry> entries;
            entries.reserve(data.size() + 1);
            entries.push_back({folder, 0, false, " puzzle "});
            for (const auto &item : data) {
                const auto j = (item.first - first) / 256;
                entries.push_back({item.first, j < 8 ? folder : 0, j % 20 == 0, item.second->name});
            }
            index.rebuild(std::move(entries));
            return index.hasTitles(folder);
        };
        rebuild(0);
        const Query query("game");
        auto search = [&](bool alphabetical) {
            auto score = [&](uint64_t id) {
                auto it = data.find(id);
                if (it == data.end()) return Rank::None;
                auto &entry = *it->second;
                entry.rank  = query.rank(entry.name, id, entry.code, entry.tags, entry.alias);
                return entry.rank;
            };
#ifdef LEGACY_PICKER
            auto result = rankedSearch(index, score);
            if (alphabetical) {
                std::stable_sort(result.begin(), result.end(), [&](uint64_t a, uint64_t b) {
                    return data.at(a)->name < data.at(b)->name;
                });
            }
            return result;
#else
            return rankedSearch(index, score, alphabetical);
#endif
        };

        // Hash entire outputs outside the timed loops.
        uint64_t checksum = 1;
        for (const auto &output : {search(false), search(true), index.browse(0), index.browse(folder)}) {
            for (auto title : output) checksum = checksum * 17 + title;
        }
        auto sample = [](const auto &output) { return output.size() + output.at(output.size() / 2); };

        // Bounce between adjacent slots near the end of the last page.
        Layout layout;
        layout.replace(index.browse(0));
        int slot      = int((layout.ids().size() - COLS) / COLS * COLS);
        uint64_t id   = layout.ids().at(slot);
        auto navigate = [&](int i) {
            const auto direction = i % 2 ? Move::Left : Move::Right;
#ifdef LEGACY_PICKER
            id   = layout.move(id, direction);
            slot = layout.offset(id);
#else
            slot = layout.moveSlot(slot, direction);
            id   = layout.ids().at(slot);
            slot = layout.offset(id, slot);
#endif
            return slot + id;
        };
        for (int i = 0; i < 10; ++i) checksum = checksum * 17 + navigate(i);

        const auto build = measure(reps, rebuild);
        const auto small = measure(3000, [&](int) { return sample(index.browse(folder)); });
        const auto root  = measure(1200, [&](int) { return sample(index.browse(0)); });
        const auto best  = measure(reps, [&](int) { return sample(search(false)); });
        const auto alpha = measure(reps, [&](int) { return sample(search(true)); });
        const auto move  = 1000 * measure(10000, navigate);
        std::printf("%6d %10.2f %10.3f %10.3f %10.2f %10.2f %10.2f %016llx\n",
                    n, build, small, root, best, alpha, move, static_cast<unsigned long long>(checksum));
    }
} // namespace

int main() {
    std::puts("Titles rebuild-us  folder-us    root-us    best-us     A-Z-us    move-ns   order checksum");
    for (int n : {180, 300, 1024, 4096, 16384}) bench(n);
}
