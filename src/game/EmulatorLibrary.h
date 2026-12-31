#pragma once

#include <atomic>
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
        // Only the on-demand scan selects an emulator's built-in ROM directory.
        bool native = false;
    };

    enum class Scan { Ready,
                      Limit,
                      Error,
                      Cancelled };

    class Index {
    public:
        static constexpr size_t MAX_BYTES   = 4 * 1024 * 1024;
        static constexpr size_t MAX_ENTRIES = 10000;
        static constexpr size_t MAX_NATIVE  = 2048;
        static constexpr size_t MAX_VISITED = 8192;
        static constexpr size_t MAX_FOLDERS = 128;

        // An invalid replacement leaves the previous snapshot usable.
        bool parse(std::string bytes);
        // Worker only. Replace scanned files on success, retaining imported and live rows.
        Scan scanNative(const std::atomic<bool> *cancel = nullptr);
        void bindInstalled(std::vector<Entry> installed);
        const std::vector<Entry> &entries() const { return rows; }
        const std::string &sortTitle(size_t i) const { return terms[i].title; }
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
    bool isRetroArch(const App &app);
    std::string label(const std::string &platform);
    // Product hints only. Installed games always use the native launch route.
    std::string virtualPlatform(const std::string &product);
    std::string nativeFolder(const std::string &platform);
    std::string contentPath(const Entry &entry);
    // Recheck immediately before handoff. Verifies this file, not companion
    // files, archive contents, BIOS requirements or game compatibility.
    bool available(const Entry &entry);
} // namespace EmulatorLibrary
