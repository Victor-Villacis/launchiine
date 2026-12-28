#include "GridOrder.h"
#include "Folders.h"
#include "fs/FSUtils.h"
#include "utils/logger.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace GridOrder {
    namespace {
        constexpr const char *DIRECTORY = "fs:/vol/external01/wiiu/launchiine";
        constexpr const char *CURRENT   = "fs:/vol/external01/wiiu/launchiine/grid-order.txt";
        constexpr const char *STAGED    = "fs:/vol/external01/wiiu/launchiine/grid-order.tmp";
        constexpr const char *PREVIOUS  = "fs:/vol/external01/wiiu/launchiine/grid-order.prev";
        constexpr size_t MAX_BYTES      = 1024 * 1024;

        using Order = std::vector<uint64_t>;

        struct Preferences {
            bool groupByStorage = false;
            std::map<uint64_t, Order> orders;
        };

        std::string encode(const Preferences &prefs) {
            std::string text = prefs.groupByStorage ? "grid-v1\t1\n" : "grid-v1\t0\n";
            char line[40];
            for (const auto &entry : prefs.orders) {
                for (auto id : entry.second) {
                    snprintf(line, sizeof(line), "%016" PRIX64 "\t%016" PRIX64 "\n", entry.first, id);
                    text += line;
                }
            }
            return text + "end\n";
        }

        bool parseId(std::string_view hex, uint64_t &id) {
            const char *end   = hex.data() + hex.size();
            const auto result = std::from_chars(hex.data(), end, id, 16);
            return result.ec == std::errc{} && result.ptr == end;
        }

        // Each record is a folder ID, a tab and a title ID. Reject partial
        // files and newer formats instead of overwriting them on the next edit.
        bool decode(std::string_view text, Preferences &prefs) {
            if (text.size() > MAX_BYTES || (text.substr(0, 10) != "grid-v1\t0\n" && text.substr(0, 10) != "grid-v1\t1\n")) {
                return false;
            }
            Preferences parsed;
            parsed.groupByStorage = text[8] == '1';
            text.remove_prefix(10);
            std::set<std::pair<uint64_t, uint64_t>> seen;
            while (text != "end\n") {
                uint64_t folder, id;
                if (text.size() < 34 || text[16] != '\t' || text[33] != '\n' ||
                    !parseId(text.substr(0, 16), folder) || !parseId(text.substr(17, 16), id) ||
                    (folder != 0 && !Folders::isFolder(folder)) || !id ||
                    (folder && Folders::isFolder(id)) || !seen.emplace(folder, id).second) {
                    return false;
                }
                parsed.orders[folder].push_back(id);
                text.remove_prefix(34);
            }
            prefs = std::move(parsed);
            return true;
        }

        enum class File { Missing,
                          Valid,
                          Invalid };

        File read(const char *path, Preferences &prefs) {
            uint8_t *bytes = nullptr;
            uint32_t size  = 0;
            errno          = 0;
            auto result    = FSUtils::LoadFileToMem(path, &bytes, &size);
            if (result <= 0 || !bytes) {
                return result == -1 && errno == ENOENT ? File::Missing : File::Invalid;
            }
            bool valid = decode({reinterpret_cast<const char *>(bytes), size}, prefs);
            free(bytes);
            return valid ? File::Valid : File::Invalid;
        }

        // FAT may refuse a rename over an existing file. Keep the previous
        // one until the verified staging file has its final name. On boot a
        // missing primary with a previous file means the swap was interrupted.
        struct Store {
            Preferences prefs;
            File primary  = File::Missing;
            bool writable = false;

            Store() {
                primary  = read(CURRENT, prefs);
                writable = primary == File::Missing ? read(PREVIOUS, prefs) != File::Invalid : primary == File::Valid;
                if (!writable) {
                    DEBUG_FUNCTION_LINE("Unreadable or unsupported grid preferences. Keeping files unchanged.");
                }
            }

            bool save(Preferences next) {
                if (!writable || !FSUtils::CreateSubfolder(DIRECTORY)) {
                    return false;
                }
                auto text = encode(next);
                if (text.size() > MAX_BYTES || FSUtils::saveBufferToFile(STAGED, text.data(), text.size()) != (int32_t) text.size()) {
                    return false;
                }
                Preferences check;
                if (read(STAGED, check) != File::Valid || check.groupByStorage != next.groupByStorage || check.orders != next.orders) {
                    return false;
                }

                if (primary == File::Valid) {
                    if (remove(PREVIOUS) != 0 && errno != ENOENT) {
                        return false;
                    }
                    if (rename(CURRENT, PREVIOUS) != 0) {
                        return false;
                    }
                    primary = File::Missing;
                }
                if (rename(STAGED, CURRENT) != 0) {
                    if (rename(PREVIOUS, CURRENT) == 0) {
                        primary = File::Valid;
                    }
                    return false;
                }
                primary = File::Valid;
                prefs   = std::move(next);
                remove(PREVIOUS);
                return true;
            }
        };

        Store &store() {
            static Store instance;
            return instance;
        }
    } // namespace

    bool automatic() {
        return store().prefs.groupByStorage;
    }

    bool setAutomatic(bool enabled) {
        if (automatic() == enabled) {
            return true;
        }
        auto next           = store().prefs;
        next.groupByStorage = enabled;
        return store().save(std::move(next));
    }

    bool hasCustom(uint64_t folder) {
        return store().prefs.orders.count(folder) != 0;
    }

    bool references(uint64_t folder) {
        const auto &orders = store().prefs.orders;
        auto root          = orders.find(0);
        return hasCustom(folder) || (root != orders.end() && std::find(root->second.begin(), root->second.end(), folder) != root->second.end());
    }

    bool reset(uint64_t folder) {
        auto next = store().prefs;
        return next.orders.erase(folder) == 0 || store().save(std::move(next));
    }

    bool move(uint64_t folder, const Order &visible, uint64_t id, size_t targetIndex) {
        if (targetIndex >= visible.size() || (folder && !Folders::isFolder(folder))) {
            return false;
        }
        auto from = std::find(visible.begin(), visible.end(), id);
        if (from == visible.end()) {
            return false;
        }
        std::set<uint64_t> present;
        for (auto item : visible) {
            if (!item || (folder && Folders::isFolder(item)) || !present.insert(item).second) {
                return false;
            }
        }
        Order edited = visible;
        edited.erase(edited.begin() + (from - visible.begin()));
        edited.insert(edited.begin() + targetIndex, id);

        // Replace only visible slots. Delayed USB titles, hidden category
        // folders and games temporarily moved elsewhere keep their old slots.
        auto next   = store().prefs;
        auto &saved = next.orders[folder];
        auto cursor = edited.begin();
        for (auto &item : saved) {
            if (present.count(item)) {
                item = *cursor++;
            }
        }
        saved.insert(saved.end(), cursor, edited.end());
        return store().save(std::move(next));
    }

    void apply(uint64_t folder, Order &visible) {
        const auto &orders = store().prefs.orders;
        auto saved         = orders.find(folder);
        if (saved == orders.end()) {
            return;
        }
        std::set<uint64_t> remaining(visible.begin(), visible.end());
        Order result;
        result.reserve(visible.size());
        for (auto id : saved->second) {
            if (remaining.erase(id)) {
                result.push_back(id);
            }
        }
        // Unranked games follow the custom positions in normal alphabetical order.
        for (auto id : visible) {
            if (remaining.erase(id)) {
                result.push_back(id);
            }
        }
        visible.swap(result);
    }
} // namespace GridOrder
