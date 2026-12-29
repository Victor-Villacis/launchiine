#include "ShelfView.h"
#include "game/Theme.h"
#include "gui/ShelfTargets.h"
#include <gx2/registers.h>

namespace Shelf {
    namespace {
        namespace T = ShelfTargets;
        GX2Color backdrop() {
            uint8_t rgba[4];
            Theme::pickerBackground(rgba);
            return GX2Color{rgba[0], rgba[1], rgba[2], 255};
        }
        glm::vec4 rgb(uint32_t c) {
            return {float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255, 1.f};
        }
        void place(GuiText &text, int x, int y, int width) {
            text.setAlignment(ALIGN_CENTERED);
            text.setPosition(x, y);
            text.setMaxWidth(width, GuiText::DOTTED);
        }
        std::string pages(const Page &p) {
            return std::to_string(1 + p.focus / ShelfLayout::PAGE) + "  /  " + std::to_string(1 + (p.total - 1) / ShelfLayout::PAGE);
        }
    } // namespace

    View::Caption::Caption(const Tile &tile, size_t i)
        : label(tile.label.c_str(), 25, Theme::textStrong()), note(tile.note.c_str(), 20, Theme::text()),
          mark(tile.mark.c_str(), 29, glm::vec4(1.f)), full((tile.description.empty() ? tile.label : tile.description).c_str(), 24, Theme::textStrong()) {
        place(label, T::x(i), T::y(i) - 33, 248);
        place(note, T::x(i), T::y(i) - 67, 248);
        place(mark, T::x(i), T::y(i) + (tile.kind == Kind::Folder ? 26 : 47), 88);
        place(full, 0, -241, 1152);
    }

    View::View(const std::string &heading, const std::string &detail, std::shared_ptr<Page> p, Images art)
        : page(std::move(p)), background(1280, 720, backdrop()), card(art.card), focus(art.focus), folder(art.folder), cart(art.cart),
          title(heading.c_str(), 36, Theme::textStrong()), subtitle(detail.c_str(), 23, Theme::text()), count(pages(*page).c_str(), 24, Theme::textStrong()),
          back("", 24, Theme::textStrong()), action("", 24, Theme::textStrong()), prev("", 22, Theme::text()), next("", 22, Theme::text()) {
        place(title, 0, 304, 1152);
        place(subtitle, 0, 259, 1152);
        place(back, T::back, T::footer, 173);
        place(prev, T::prev, T::footer, 173);
        place(count, 0, T::footer, 180);
        place(next, T::next, T::footer, 173);
        place(action, T::action, T::footer, 173);
        for (auto *image : {&background, &card, &focus, &folder, &cart}) image->setAlignment(ALIGN_CENTERED);
        focus.setColorIntensity(Theme::isDark() ? Theme::accent() : rgb(0x007498));
        captions.reserve(page->tiles.size());
        for (size_t i = 0; i < page->tiles.size(); ++i) captions.emplace_back(std::make_unique<Caption>(page->tiles[i], i));
    }

    void View::setKeys(const Controllers::Device &device, bool remote) {
        using Controllers::Button;
        back.setText((std::string(device.key(Button::B)) + "   Back").c_str());
        const bool start = !page->visible.empty();
        action.setText((std::string(device.key(Button::A)) + (start ? "   Start" : "   Open")).c_str());
        prev.setText((std::string(remote ? "-" : device.key(Button::L)) + "   Previous").c_str());
        next.setText((std::string(remote ? "+" : device.key(Button::R)) + "   Next").c_str());
    }

    void View::draw(CVideo *video) {
        GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
        background.draw(video);
        title.draw(video);
        subtitle.draw(video);
        card.setColorIntensity(Theme::isDark() ? rgb(0x303d51) : glm::vec4(1.f));
        card.setScaleX(1.f);
        card.setScaleY(1.f);
        for (size_t i = 0; i < captions.size(); ++i) {
            const auto &tile = page->tiles[i];
            auto &c          = *captions[i];
            const int x = T::x(i), y = T::y(i);
            card.setPosition(x, y);
            card.draw(video);
            if (page->local() == i) {
                focus.setPosition(x, y);
                focus.draw(video);
                c.full.draw(video);
            }
            auto *source = tile.liveId && page->icon ? page->icon(tile.liveId) : nullptr;
            if (source != c.source) {
                c.icon.reset();
                c.source = source;
                if (source && source->getTexture() && source->getWidth() > 0 && source->getHeight() > 0) {
                    c.icon = std::make_unique<GuiImage>(source);
                    c.icon->setAlignment(ALIGN_CENTERED);
                    c.icon->setScale(92.f / std::max(source->getWidth(), source->getHeight()));
                    c.icon->setPosition(x, y + 39);
                }
            }
            if (c.icon) c.icon->draw(video);
            else {
                auto &glyph = tile.kind == Kind::Folder ? folder : cart;
                glyph.setColorIntensity(rgb(tile.rgb));
                glyph.setPosition(x, y + 39);
                glyph.draw(video);
                c.mark.draw(video);
            }
            c.label.draw(video);
            c.note.draw(video);
        }
        card.setScaleX(184.f / 276);
        card.setScaleY(56.f / 202);
        auto control = [&](int x, GuiText &text) {
            card.setPosition(x, T::footer);
            card.draw(video);
            text.draw(video);
        };
        control(T::back, back);
        control(T::action, action);
        if (page->total > ShelfLayout::PAGE) count.draw(video);
        if (page->first()) control(T::prev, prev);
        if (page->end() < page->total) control(T::next, next);
        GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
        page->drawn = true;
    }
} // namespace Shelf
