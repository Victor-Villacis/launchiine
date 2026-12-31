#pragma once
#include "ShelfPage.h"
#include "system/Controllers.h"
#include <gui/GuiImage.h>
#include <gui/GuiText.h>
#include <memory>

namespace Shelf {
    struct Images {
        GuiImageData *card, *focus, *folder, *cart;
    };

    class View : public GuiElement {
    public:
        View(const std::string &title, const std::string &subtitle, std::shared_ptr<Page> page, Images art);
        void draw(CVideo *video) override;
        void setKeys(const Controllers::Device &device, bool remote);

    private:
        struct Caption {
            Caption(const Tile &tile, size_t index);
            GuiText label, note, mark, full;
            GuiImageData *source = nullptr;
            std::unique_ptr<GuiImage> icon;
        };
        std::shared_ptr<Page> page;
        GuiImage background, card, focus, folder, cart;
        GuiText title, subtitle, count, back, action, prev, next;
        std::vector<std::unique_ptr<Caption>> captions;
    };
} // namespace Shelf
