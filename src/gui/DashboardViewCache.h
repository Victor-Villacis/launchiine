#pragma once

#include "game/GameDb.h"
#include "gui/GamePicker.h"
#include <algorithm>
#include <array>
#include <memory>
#include <utility>

namespace Dashboard {
    // Visible thumbnails are bound by title ID, independent of their position.
    // Retiring a texture must still use the render thread's deferred deletes.
    template<class Image, class Retire>
    class PosterPage {
    public:
        void clear() {
            slots = {};
            next  = slots.size();
        }

        Image *cover(uint64_t id) const {
            for (const auto &p : slots) {
                if (p.id == id) return p.image.get();
            }
            return nullptr;
        }

        template<class Catalog, class Upload>
        void refresh(const Catalog &catalog, const std::vector<uint64_t> &ids, int page, Upload upload) {
            if (page < 0) return;
            const size_t first = size_t(page) * slots.size();
            const size_t count = first < ids.size() ? std::min(slots.size(), ids.size() - first) : 0;
            // No map lookups, string copies or cache locks on a settled page.
            bool changed = keyRevision != catalog.keyRevision();
            for (size_t i = 0; !changed && i < slots.size(); ++i) {
                changed = slots[i].id != (i < count ? ids[first + i] : 0);
            }
            if (changed) {
                std::array<Poster, GamePicker::PER_PAGE> updated{};
                for (size_t i = 0; i < count; ++i) {
                    const auto id = ids[first + i];
                    auto &slot    = updated[i];
                    for (auto &old : slots) {
                        if (old.id == id) {
                            slot = std::move(old);
                            break;
                        }
                    }
                    if (slot.id != id || keyRevision != catalog.keyRevision()) {
                        auto key = catalog.keyFor(id);
                        if (slot.key != key) {
                            slot.image.reset();
                            slot.source.reset();
                            slot.key = std::move(key);
                        }
                        slot.id = id;
                    }
                }
                slots       = std::move(updated);
                keyRevision = catalog.keyRevision();
                next        = 0;
            }
            const auto revision = GameDb::generation();
            if (generation != revision) {
                generation = revision;
                for (auto &p : slots) {
                    if (p.image && p.source.expired()) p.image.reset();
                }
                next = 0;
            }
            // Resume after the last upload. Earlier misses need another look
            // only when the worker publishes a new result.
            while (next < count) {
                auto &p = slots[next++];
                if (p.image || p.key.empty()) continue;
                auto pixels = GameDb::peekCover(p.key);
                if (!pixels) continue;
                p.image.reset(upload(*pixels));
                if (p.image) p.source = pixels;
                break;
            }
        }

    private:
        struct Poster {
            uint64_t id = 0;
            std::string key;
            std::weak_ptr<const GameDb::Cover> source;
            std::unique_ptr<Image, Retire> image;
        };
        std::array<Poster, GamePicker::PER_PAGE> slots{};
        uint32_t keyRevision = 0, generation = 0;
        size_t next = 0;
    };
} // namespace Dashboard
