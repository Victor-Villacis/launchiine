#pragma once

#include "gui/GridViewport.h"
#include "gui/ShelfLayout.h"
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class GuiImageData;

namespace Shelf {
    enum class Kind { Folder,
                      Installed,
                      Cartridge };
    struct Tile {
        Kind kind;
        std::string label, note, mark;
        uint32_t rgb;
        uint64_t liveId;
        std::string description;
    };

    // An absolute cursor survives page turns. Only the current screen owns
    // labels, commands and icon requests, even for a large SD directory.
    struct Page {
        using Reopen = std::function<void(size_t)>;
        Page(size_t count, size_t position, Reopen open)
            : total(count), focus(count ? std::min(count - 1, position) : 0), reopen(std::move(open)) {}
        size_t first() const { return focus / ShelfLayout::PAGE * ShelfLayout::PAGE; }
        size_t end() const { return first() + std::min(total - first(), ShelfLayout::PAGE); }
        size_t local() const { return focus - first(); }
        void add(Kind kind, std::string label, std::string note, std::string mark, uint32_t rgb, uint64_t liveId = 0, std::string description = {}) {
            if (tiles.size() >= end() - first()) return;
            if (kind != Kind::Installed) liveId = 0;
            tiles.push_back({kind, std::move(label), std::move(note), std::move(mark), rgb, liveId, std::move(description)});
            if (liveId) visible.push_back(liveId);
        }

        size_t total, focus;
        bool drawn = false;
        GamePicker::GridPointer pointer;
        Reopen reopen;
        std::vector<Tile> tiles;
        std::vector<uint64_t> visible;
        std::function<GuiImageData *(uint64_t)> icon;
    };
} // namespace Shelf
