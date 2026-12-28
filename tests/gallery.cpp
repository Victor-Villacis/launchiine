// The gallery only reads cached pixels. A call that requested a download
// or changed the TV's selection would fail to link in this fixture.
#include "gui/Gallery.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <map>
#include <new>
#include <numeric>

namespace GameDb {
    std::map<std::string, std::shared_ptr<Cover>> images;
    uint32_t revision = 0;
    unsigned peeks    = 0;
    uint32_t generation() { return revision; }
    std::shared_ptr<const Cover> peekCover(const std::string &key) {
        ++peeks;
        const auto it = images.find(key);
        return it == images.end() ? nullptr : it->second;
    }
    void publish(std::string key, uint16_t tag) {
        images[key] = std::make_shared<Cover>(Cover{1, 1, {tag}});
        ++revision;
    }
} // namespace GameDb

namespace {
    struct Catalog {
        mutable unsigned lookups = 0;
        uint32_t revision        = 0;
        std::map<uint64_t, std::string> changes;
        uint32_t keyRevision() const { return revision; }
        std::string keyFor(uint64_t id) const {
            assert(id);
            ++lookups;
            const auto it = changes.find(id);
            return it == changes.end() ? std::to_string(id) : it->second;
        }
    };

    unsigned uploads = 0, retired = 0;
    struct Retire {
        void operator()(uint16_t *image) const {
            ++retired;
            delete image;
        }
    };
    using Cache = Gallery::Cache<uint16_t, Retire>;

    void refresh(Cache &cache, const Catalog &catalog, const Gallery::Window &ids) {
        const auto before = uploads;
        cache.refresh(ids, catalog, [](const GameDb::Cover &pixels) -> uint16_t * {
            ++uploads;
            return new uint16_t(pixels.pixels.at(0));
        });
        assert(uploads - before <= 1 && retired <= uploads && uploads - retired <= 4);
        assert(!cache.cover(0) && !cache.cover(ids[2]));
    }

    void bounds() {
        const Gallery::Window blank{};
        assert(Gallery::window({}, 0, 1) == blank);
        assert(Gallery::window({0, 1}, 0, 0) == blank);
        for (int slot : {INT_MIN, -1, 2, INT_MAX}) assert(Gallery::window({1, 2}, slot, 1) == blank);
        assert(Gallery::window({1, 2}, 0, 2) == blank);
        for (int n : {1, 2, 3, 4, 5, 6, 300, 500, 1000}) {
            std::vector<uint64_t> order(n);
            std::iota(order.begin(), order.end(), 0x0005000010000000ULL);
            for (int i = 0; i < n; ++i) {
                const auto ids = Gallery::window(order, i, order[i]);
                for (int j = 0; j < 5; ++j) {
                    const auto slot = i + j - 2;
                    assert(ids[j] == (slot < 0 || slot >= n ? 0 : order[slot]));
                }
            }
        }
    }

    void navigation() {
        using namespace GameDb;
        Cache cache;
        Catalog catalog;
        const Gallery::Window first{1, 2, 3, 4, 5};
        for (uint16_t id : {1, 2, 3, 4}) publish(std::to_string(id), id);
        refresh(cache, catalog, first);
        assert(cache.cover(2) && !cache.cover(1) && !cache.cover(4));
        refresh(cache, catalog, first);
        assert(cache.cover(4) && !cache.cover(1));
        refresh(cache, catalog, first);
        assert(cache.cover(1));
        refresh(cache, catalog, first);
        assert(!cache.cover(5) && peeks == 4 && uploads == 3 && catalog.lookups == 4);
        for (int i = 0; i < 600; ++i) refresh(cache, catalog, first);
        assert(peeks == 4 && uploads == 3 && catalog.lookups == 4);
        publish("5", 5);
        refresh(cache, catalog, first);
        assert(cache.cover(5) && uploads == 4 && peeks == 5);

        auto *left  = cache.cover(2);
        auto *right = cache.cover(4);
        refresh(cache, catalog, {5, 4, 3, 2, 1});
        assert(cache.cover(2) == left && cache.cover(4) == right && uploads == 4);
        refresh(cache, catalog, {2, 3, 4, 5, 6});
        assert(cache.cover(2) == left && cache.cover(3) && !cache.cover(1) && !cache.cover(4) && retired == 2);

        // An arriving duplicate product changes the title's catalog key.
        // Keep the old donor's art hidden while a replacement is missing.
        catalog.changes[2] = "late";
        ++catalog.revision;
        refresh(cache, catalog, first);
        assert(!cache.cover(2));
        publish("late", 72);
        refresh(cache, catalog, first);
        assert(cache.cover(2) && *cache.cover(2) == 72);
        images.erase("late");
        ++revision;
        refresh(cache, catalog, first);
        assert(!cache.cover(2));

        // Repeated rows share one image. The center belongs only to the TV.
        refresh(cache, catalog, {5, 3, 3, 5, 3});
        assert(cache.cover(5) && uploads == retired + 1);
        refresh(cache, catalog, {});
        assert(uploads == retired);
        refresh(cache, catalog, {0, 0, 1, 3, 0});
        assert(cache.cover(3));
        cache.clear();
        cache.clear();
        assert(!cache.cover(3) && uploads == retired);
        refresh(cache, catalog, {0, 0, 1, 3, 0});
        assert(cache.cover(3));
    }

    void streamingAfterFailure(bool allocationFailure) {
        using namespace GameDb;
        Cache cache;
        Catalog catalog;
        const Gallery::Window ids{0, 1, 2, 3, 0};
        publish("1", 1);
        publish("3", 3);
        unsigned attempts = 0;
        auto upload = [&](const Cover &pixels) -> uint16_t * {
            ++attempts;
            if (pixels.pixels.at(0) == 1) {
                if (allocationFailure) throw std::bad_alloc();
                return nullptr;
            }
            ++uploads;
            return new uint16_t(pixels.pixels.at(0));
        };

        // Continuous worker publications must not let a broken first cover
        // consume every frame's upload budget and starve its neighbors.
        for (int frame = 0; frame < 60; ++frame) {
            publish("other", frame);
            cache.refresh(ids, catalog, upload);
            if (!frame) assert(attempts == 1 && !cache.cover(3));
            else assert(attempts == 2 && cache.cover(3) && *cache.cover(3) == 3);
        }
        assert(!cache.cover(1));
        // A consumer can still hold the old pixels after replacement.
        const auto old = images.at("1");
        publish("1", 11);
        cache.refresh(ids, catalog, upload);
        assert(attempts == 3 && cache.cover(1) && *cache.cover(1) == 11);
    }

    void selectedCoverFailure() {
        CoverUpload preview;
        auto image = std::make_shared<GameDb::Cover>();
        unsigned attempts = 0;
        auto upload = [&](const auto &) {
            ++attempts;
            throw std::bad_alloc();
        };
        assert(!preview.attempt(nullptr, upload));
        for (int i = 0; i < 600; ++i) assert(preview.attempt(image, upload) == (i == 0));
        assert(attempts == 1 && image.use_count() == 1);
        preview.reset();
        assert(preview.attempt(image, upload));
        auto replacement = std::make_shared<GameDb::Cover>();
        assert(preview.attempt(replacement, upload));
        replacement.reset();
        assert(attempts == 3 && preview.expired());
    }

    void failedUpload() {
        Cache cache;
        Catalog catalog;
        const Gallery::Window ids{0, 1, 2, 3, 0};
        unsigned attempts = 0;
        for (int i = 0; i < 600; ++i) {
            const auto before = attempts;
            cache.refresh(ids, catalog, [&](const GameDb::Cover &) -> uint16_t * {
                ++attempts;
                return nullptr;
            });
            assert(attempts - before <= 1);
        }
        assert(attempts == 2 && !cache.cover(1) && !cache.cover(3));
        GameDb::publish("1", 41);
        refresh(cache, catalog, ids);
        assert(cache.cover(1) && *cache.cover(1) == 41);
    }
} // namespace

int main() {
    bounds();
    navigation();
    assert(uploads == retired);
    failedUpload();
    selectedCoverFailure();
    streamingAfterFailure(false);
    streamingAfterFailure(true);
    assert(uploads == retired);
    std::puts("Gallery PASS for 1,000-title navigation, stale keys, cache priority, idle frames and bounded retirement");
}
