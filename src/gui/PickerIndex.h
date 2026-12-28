#pragma once

#include "game/Folders.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include <string_view>
#include <tuple>
#include <vector>

namespace GamePicker {
    //! One alphabetical index for the main grid, folders and library-wide search.
    //! A rebuild borrows the normalized names only for sorting. It retains IDs
    //! so a renamed or deleted tile cannot leave a dangling string or GUI pointer.
    class Index {
    public:
        struct Entry {
            uint64_t id;
            uint64_t folder;
            bool system;
            std::string_view name;
        };

        void rebuild(std::vector<Entry> entries) {
            std::sort(entries.begin(), entries.end(), [](const Entry &left, const Entry &right) {
                return std::make_tuple(group(left), left.name, left.id) < std::make_tuple(group(right), right.name, right.id);
            });

            rows.clear();
            rows.reserve(entries.size());
            populated.clear();
            for (const auto &entry : entries) {
                rows.push_back({entry.id, entry.folder});
                if (entry.folder != 0) {
                    populated.insert(entry.folder);
                }
            }
        }

        bool hasTitles(uint64_t folder) const {
            return populated.count(folder) != 0;
        }

        std::vector<uint64_t> browse(uint64_t folder) const {
            std::vector<uint64_t> result;
            result.reserve(rows.size());
            for (const auto &row : rows) {
                if (row.folder == folder && (!Folders::isFolder(row.id) || hasTitles(row.id))) {
                    result.push_back(row.id);
                }
            }
            return result;
        }

        //! Search includes titles in all folders but never the folder icons.
        //! Resolve search fields lazily so a new product code can change the
        //! matches without rebuilding the alphabetical index.
        template<typename Matches>
        std::vector<uint64_t> search(Matches matches) const {
            std::vector<uint64_t> result;
            result.reserve(rows.size());
            for (const auto &row : rows) {
                if (!Folders::isFolder(row.id) && matches(row.id)) {
                    result.push_back(row.id);
                }
            }
            return result;
        }

    private:
        enum class Group {
            SystemFolder,
            HomebrewFolder,
            StorageFolder,
            UserFolder,
            SystemApp,
            Game
        };

        static Group group(const Entry &entry) {
            if (entry.id == Folders::FOLDER_SYSTEM) {
                return Group::SystemFolder;
            }
            if (entry.id == Folders::FOLDER_HOMEBREW) {
                return Group::HomebrewFolder;
            }
            if (Folders::isStorageFolder(entry.id)) {
                return Group::StorageFolder;
            }
            if (Folders::isUserFolder(entry.id)) {
                return Group::UserFolder;
            }
            return entry.system ? Group::SystemApp : Group::Game;
        }

        struct Row {
            uint64_t id;
            uint64_t folder;
        };
        std::vector<Row> rows;
        std::set<uint64_t> populated;
    };
} // namespace GamePicker
