#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace EmulatorLibrary {
    struct Entry {
        std::string key, platform, path, title, publisher, genre, year, players, collection, preferred;
        uint64_t bytes = 0;
        // Only a trusted live snapshot can set this. Never parsed from TSV.
        uint64_t liveId = 0;
    };

    class Index {
    public:
        static constexpr size_t MAX_BYTES   = 4 * 1024 * 1024;
        static constexpr size_t MAX_ENTRIES = 10000;

        // An invalid replacement leaves the previous snapshot usable.
        bool parse(std::string bytes);
        void bindInstalled(std::vector<Entry> installed);
        const std::vector<Entry> &entries() const { return rows; }
        std::vector<size_t> search(const std::string &text, const std::string &platform = {}, const std::string &collection = {}) const;

    private:
        struct Terms {
            std::string title, metadata;
        };
        static Terms termsFor(const Entry &entry);
        std::vector<Entry> rows;
        std::vector<Terms> terms;
    };

    struct App {
        uint64_t id = 0;
        std::string name;
    };

    // Only suggest a recognized menu entry. The catalog cannot supply an
    // executable path, grant ownership, or prove an emulator core is present.
    std::vector<App> compatible(const std::string &platform, const std::vector<App> &live);
    std::string label(const std::string &platform);
    // Product hints only. Installed games always use the native launch route.
    std::string virtualPlatform(const std::string &product);
    std::string contentPath(const Entry &entry);
    // Recheck immediately before handoff. Verifies this file, not companion
    // files, archive contents, BIOS requirements or game compatibility.
    bool available(const Entry &entry);
} // namespace EmulatorLibrary
