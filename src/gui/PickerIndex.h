#pragma once

#include "game/Folders.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <string_view>
#include <vector>

namespace GamePicker {
    //! One alphabetical index for the main grid, folders and library-wide search.
    //! A rebuild borrows the normalized names only for sorting. It retains IDs
    //! so a renamed or deleted tile cannot leave a dangling string or GUI pointer.
    class Index {
        enum class Group : uint8_t {
            SystemFolder,
            HomebrewFolder,
            StorageFolder,
            UserFolder,
            Title
        };

        static Group classify(uint64_t id) {
            if (id == Folders::FOLDER_SYSTEM) {
                return Group::SystemFolder;
            }
            if (id == Folders::FOLDER_HOMEBREW) {
                return Group::HomebrewFolder;
            }
            if (Folders::isStorageFolder(id)) {
                return Group::StorageFolder;
            }
            if (Folders::isUserFolder(id)) {
                return Group::UserFolder;
            }
            return Group::Title;
        }

    public:
        struct Entry {
            Entry(uint64_t id, uint64_t folder, bool system, std::string_view name)
                : id(id), folder(folder), system(system), group(classify(id)), name(name) {}

            uint64_t id;
            uint64_t folder;
            bool system;
            Group group;
            std::string_view name;
        };

        struct Title {
            uint64_t id;
            bool system;
            bool sameName;
        };

        void rebuild(std::vector<Entry> entries) {
            // A-Z ignores the system/game boundary. Keep equal names in
            // system-first, ID order, ready for both search modes.
            std::sort(entries.begin(), entries.end(), [](const Entry &left, const Entry &right) {
                if (left.group != right.group) return left.group < right.group;
                const int order = left.name.compare(right.name);
                if (order) return order < 0;
                if (left.group == Group::Title && left.system != right.system) return left.system;
                return left.id < right.id;
            });

            titles.clear();
            titles.reserve(entries.size());
            contents.clear();

            std::string_view previous;
            for (const auto &entry : entries) {
                if (entry.group == Group::Title) {
                    titles.push_back({entry.id, entry.system, !titles.empty() && entry.name == previous});
                    previous = entry.name;
                    if (!entry.system) continue;
                }
                contents[entry.folder].push_back(entry.id);
            }
            // The grid still shows folder icons first, then system apps,
            // then other titles. Resolve empty folders only after all moves.
            for (const auto &entry : entries) {
                if (!entry.system && entry.group == Group::Title) contents[entry.folder].push_back(entry.id);
            }
            for (auto &pair : contents) {
                auto &ids = pair.second;
                if (!Folders::isFolder(ids.front())) continue;
                ids.erase(std::remove_if(ids.begin(), ids.end(), [this](uint64_t id) {
                              return Folders::isFolder(id) && !hasTitles(id);
                          }),
                          ids.end());
            }
        }

        bool hasTitles(uint64_t folder) const {
            return folder && contents.count(folder) != 0;
        }

        std::vector<uint64_t> browse(uint64_t folder) const {
            const auto it = contents.find(folder);
            if (it == contents.end()) return {};
            return it->second;
        }

        const std::vector<Title> &searchTitles() const { return titles; }

    private:
        std::vector<Title> titles;
        std::map<uint64_t, std::vector<uint64_t>> contents;
    };
} // namespace GamePicker
