#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace OfflineLibrary {
    enum class Scope { Mine,
                       Installers,
                       All };
    enum class Facet { Platform,
                       Genre,
                       Publisher,
                       Year };

    struct Live {
        uint64_t id = 0;
        std::string title, product, platform, storage;
        bool favorite = false;
        std::string shortName;
    };

    struct Query {
        Scope scope = Scope::Mine;
        std::string text, genre, publisher, platform;
        unsigned year = 0, players = 0;
        bool wishlistOnly = false;
    };

    struct Entry {
        std::string_view key, product, title, platform, region, genre, publisher, aliases, kind, folder;
        // Catalog IDs identify editions. Only liveId comes from the current
        // menu scan, and even it must pass the existing launch preflight.
        uint64_t titleId = 0, liveId = 0;
        unsigned year = 0, players = 0;
        std::string_view storage;
        bool favorite = false;
    };

    // Single owner. Never bind while a reader holds a view or result index.
    // Entry strings refer to the owned TSV or the current live snapshot.
    class Index {
    public:
        static constexpr size_t MAX_BYTES   = 12 * 1024 * 1024;
        static constexpr size_t MAX_ENTRIES = 24000;

        Index();
        ~Index();
        Index(const Index &) = delete;
        Index &operator=(const Index &) = delete;
        bool parse(std::string bytes);
        void bind(std::vector<Live> titles);
        // Original snapshot, including duplicates. Borrow only until the next bind or parse.
        const std::vector<Live> &boundTitles() const;
        size_t size() const;
        size_t installers() const;
        const Entry &at(size_t i) const;
        const std::vector<std::string> &facets(Facet f) const;
        std::vector<uint32_t> search(const Query &query, const std::set<std::string> &wishlist) const;
        bool approximate() const { return fuzzy; }

    private:
        struct Data;
        std::unique_ptr<Data> data;
        mutable bool fuzzy = false;
    };
} // namespace OfflineLibrary
