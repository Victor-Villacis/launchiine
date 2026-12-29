#pragma once

#include "OfflineLibrary.h"
#include "TitleId.h"
#include <array>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace GameSources {
    enum class Group { Native,
                       Digital,
                       VC,
                       Wii,
                       Apps,
                       Other,
                       Count };

    // Built once on the library worker after Index::bind. Only IDs survive
    // the rebuild. The caller still verifies the live title before launching.
    struct Library {
        void rebuild(const OfflineLibrary::Index &index, const std::vector<OfflineLibrary::Live> &snapshot) {
            for (auto &group : groups) group.clear();
            std::unordered_map<uint64_t, const OfflineLibrary::Live *> byId;
            byId.reserve(snapshot.size());
            for (const auto &live : snapshot) {
                if (isCatalogTitleId(live.id) || isHomebrewTitle(live.id)) byId.emplace(live.id, &live);
            }

            // The unfiltered Mine scope is already deduplicated and sorted
            // by the full normalized live name, with ID as the final tie break.
            for (auto row : index.search({}, {})) {
                const auto &entry = index.at(row);
                const auto found  = byId.find(entry.liveId);
                if (found == byId.end()) continue;
                const auto group = classify(entry, *found->second);
                groups[static_cast<size_t>(group)].push_back(entry.liveId);
            }
        }

        const std::vector<uint64_t> &titles(Group group) const {
            static const std::vector<uint64_t> empty;
            const auto i = static_cast<size_t>(group);
            return i < groups.size() ? groups[i] : empty;
        }

    private:
        std::array<std::vector<uint64_t>, static_cast<size_t>(Group::Count)> groups;

        // Index::bind also supports name/product search matches and synthetic
        // installer rows. Neither establishes an exact catalog edition.
        static bool exactEdition(const OfflineLibrary::Entry &entry, const OfflineLibrary::Live &live) {
            if (entry.key.substr(0, 2) != "U:" || entry.titleId != live.id || entry.product.size() < 4) return false;
            std::string_view code = live.product;
            if (code.substr(0, 6) == "WUP-P-" || code.substr(0, 6) == "WUP-N-") {
                code.remove_prefix(6);
                if (code.size() != 4 && (code.size() != 9 || code[4] != '/')) return false;
            } else if (code.size() != 4 && code.size() != 6) {
                return false;
            }
            if (code.substr(0, 4) != entry.product.substr(0, 4)) return false;
            if (code.size() == 4) return true;
            // GameTDB's optional last two characters identify the publisher.
            // Compare them only when both sources include a company code.
            auto company = code.substr(code.size() == 9 ? 5 : 4);
            if (company.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != company.npos) return false;
            return entry.product.size() == 4 || entry.product.substr(4) == company.substr(company.size() - 2);
        }

        static Group classify(const OfflineLibrary::Entry &entry, const OfflineLibrary::Live &live) {
            if (isHomebrewTitle(live.id)) return Group::Apps;
            // Wii mode, including injects, takes precedence over donor metadata.
            const std::string_view platform = live.platform;
            if (platform == "Wii") return Group::Wii;
            if (platform == "Virtual Console" || platform == "NES" || platform == "Super NES" ||
                platform == "Nintendo 64" || platform == "Nintendo DS" || platform == "Game Boy Advance" ||
                platform == "TurboGrafx-16") return Group::VC;

            if (!exactEdition(entry, live)) return Group::Other;
            if (entry.platform == "Wii") return Group::Wii;
            if (entry.kind.substr(0, 3) == "VC-") return Group::VC;
            if (entry.platform != "Wii U") return Group::Other;
            // Catalog category only. WUP-N also appears on VC and channels,
            // and WUP-P appears on both packaged and eShop releases.
            if (entry.kind == "eShop") return Group::Digital;
            if (entry.kind == "WiiU") return Group::Native;
            if (entry.kind == "Channel") return Group::Apps;
            return Group::Other;
        }
    };
} // namespace GameSources
