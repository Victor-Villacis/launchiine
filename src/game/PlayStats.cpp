#include "PlayStats.h"
#include "Accounts.h"
#include "TitleId.h"
#include <algorithm>
#include <coreinit/dynload.h>
#include <nn/pdm.h>

namespace PlayStats {
    namespace {
        constexpr uint32_t MAX_RECORDS = 4096;
        constexpr size_t TOP_COUNT     = 10;
        using Record                   = nn::pdm::PlayStats;

        // Some runtimes implement only the diary calls. Keep those missing
        // exports out of the launcher's required imports. Signatures match
        // <nn/pdm/pdm_cpp.h> in the pinned WUT.
        struct Session {
            OSDynLoad_Module module               = nullptr;
            decltype(&nn::pdm::Finalize) finalize = nullptr;
            uint32_t slot                         = Accounts::currentSlot();

            Session(const Session &) = delete;
            Session &operator=(const Session &) = delete;

            Session() {
                OSDynLoad_Module handle = nullptr;
                if (!slot || slot > 12 || OSDynLoad_Acquire("nn_pdm", &handle) != OS_DYNLOAD_OK || !handle) return;
                module     = handle;
                auto start = find<decltype(&nn::pdm::Initialize)>("Initialize__Q2_2nn3pdmFv");
                auto stop  = find<decltype(finalize)>("Finalize__Q2_2nn3pdmFv");
                if (start && stop && start() == 0) finalize = stop;
            }

            ~Session() {
                if (finalize) finalize();
                if (module) OSDynLoad_Release(module);
            }

            template<typename F>
            F find(const char *symbol) const {
                void *address = nullptr;
                if (OSDynLoad_FindExport(module, false, symbol, &address) != OS_DYNLOAD_OK) return nullptr;
                return reinterpret_cast<F>(address);
            }
        };

        Entry entry(const Record &row) {
            return {row.title_id, row.playtime, row.times_played};
        }
    } // namespace

    std::optional<Entry> forTitle(uint64_t id) {
        if (!isCatalogTitleId(id)) return std::nullopt;
        Session session;
        if (!session.finalize) return std::nullopt;
        auto query = session.find<decltype(&nn::pdm::GetPlayStatsOfTitleId)>("GetPlayStatsOfTitleId__Q2_2nn3pdmFPQ3_2nn3pdm9PlayStatsiUL");
        Record row{};
        if (!query || query(&row, session.slot, id) != 0 || row.title_id != id) return std::nullopt;
        return entry(row);
    }

    std::optional<std::vector<Entry>> mostPlayed() {
        Session session;
        if (!session.finalize) return std::nullopt;
        using List     = uint32_t (*)(uint32_t *, Record *, uint32_t, uint32_t);
        auto length    = session.find<decltype(&nn::pdm::GetPlayStatsLength)>("GetPlayStatsLength__Q2_2nn3pdmFPii");
        auto fetch     = session.find<List>("GetPlayStats__Q2_2nn3pdmFPiPQ3_2nn3pdm9PlayStatsiT3");
        uint32_t count = 0, received = 0;
        if (!length || !fetch || length(&count, session.slot) != 0 || count > MAX_RECORDS) return std::nullopt;
        std::vector<Entry> result;
        if (!count) return result;
        std::vector<Record> rows(count);
        // A partial snapshot cannot establish the actual most-played order.
        if (fetch(&received, rows.data(), session.slot, count) != 0 || received != count) return std::nullopt;
        for (uint32_t i = 0; i < received; ++i) {
            const auto &row = rows[i];
            if (isCatalogTitleId(row.title_id) && (row.playtime || row.times_played)) result.push_back(entry(row));
        }
        const auto limit = std::min(result.size(), TOP_COUNT);
        std::partial_sort(result.begin(), result.begin() + limit, result.end(), [](const Entry &a, const Entry &b) {
            if (a.minutes != b.minutes) return a.minutes > b.minutes;
            if (a.timesPlayed != b.timesPlayed) return a.timesPlayed > b.timesPlayed;
            return a.id < b.id;
        });
        result.resize(limit);
        return result;
    }
} // namespace PlayStats
