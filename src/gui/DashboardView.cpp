#include "DashboardView.h"
#include "game/Theme.h"
#include "menu/TitleCatalog.h"
#include "utils/AsyncExecutor.h"
#include <gx2/registers.h>

namespace {
    GX2Color accent() {
        auto c = Theme::accent();
        return (GX2Color){(uint8_t) (255 * c.r), (uint8_t) (255 * c.g), (uint8_t) (255 * c.b), 255};
    }

    void change(GuiText &label, std::string &shown, const std::string &value) {
        if (shown == value) return;
        shown = value;
        label.setText(shown.c_str());
    }
} // namespace

namespace Dashboard {
    View::Caption::Caption()
        : label("", 27, Theme::textStrong()), count("", 20, Theme::textMuted()), prompt("", 23, Theme::textMuted()) {
        label.setMaxWidth(166, GuiText::DOTTED);
        count.setMaxWidth(166, GuiText::DOTTED);
        prompt.setMaxWidth(710, GuiText::DOTTED);
    }

    View::View()
        : stripe(1068, 151, accent()), focus(6, 95, accent()), border(1, 1, accent()),
          heading("", 34, Theme::textStrong()) {
        heading.setPosition(0, 275);
        heading.setMaxWidth(920, GuiText::DOTTED);
        heading.setBlurGlowColor(5.0f, Theme::labelGlow());
        for (int i = 0; i < ROWS; ++i) {
            captions[i].label.setPosition(-444, Y(i) + 17);
            captions[i].count.setPosition(-444, Y(i) - 17);
            captions[i].prompt.setPosition(83, Y(i));
        }
    }

    View::~View() {
        clearCovers();
    }

    void View::drawRows(CVideo *video, const Rows &rows, int selected) {
        for (int i = 0; i < ROWS; ++i) {
            const auto &row = rows[i];
            auto &caption   = captions[i];
            bool current    = row.contains(selected);
            stripe.setAlpha(current ? 0.18f : 0.055f);
            stripe.setPosition(0, Y(i));
            stripe.draw(video);
            if (current) {
                focus.setPosition(-532, Y(i));
                focus.draw(video);
            }
            change(caption.label, caption.name, row.name());
            if (row.count()) {
                if (caption.countText.empty() || row.cursor != caption.cursor || row.count() != caption.total) {
                    caption.cursor = row.cursor;
                    caption.total  = row.count();
                    change(caption.count, caption.countText, std::to_string(row.cursor + 1) + " / " + std::to_string(row.count()));
                }
            } else {
                change(caption.count, caption.countText, "Empty");
                caption.total      = 0;
                const char *prompt = row.kind == Row::Favorites ? "Add a favorite from the Quick menu" : row.kind == Row::Recent ? (QuickSettings::get().history ? "Recent games appear here unless already in Favorites" : "Recent launches are off in Menu preferences")
                                                                                                                                 : "Other games and folders appear here";
                if (caption.promptText != prompt) change(caption.prompt, caption.promptText, prompt);
                caption.prompt.draw(video);
            }
            caption.label.draw(video);
            caption.count.draw(video);
        }
    }

    void View::drawHeading(CVideo *video, const std::string &name) {
        change(heading, headingText, name);
        heading.draw(video);
    }

    void View::Poster::clear() {
        if (image) AsyncExecutor::pushForDelete(image);
        image = nullptr;
        source.reset();
        key.clear();
        id = 0;
    }

    void View::clearCovers() {
        for (auto &p : posters) p.clear();
        pending = true;
    }

    void View::refreshCovers(const TitleCatalog *catalog, const std::vector<uint64_t> &ids, int page) {
        if (!catalog || page < 0) return;
        // Keep only this page. A key can change after a delayed USB match.
        size_t first        = size_t(page) * posters.size();
        const auto revision = GameDb::generation();
        bool check          = pending || revision != generation;
        generation          = revision;
        pending             = false;
        bool uploaded       = false;
        for (size_t i = 0; i < posters.size(); ++i) {
            auto &p  = posters[i];
            auto id  = first + i < ids.size() ? ids[first + i] : 0;
            auto key = id ? catalog->keyFor(id) : std::string();
            if (id != p.id || key != p.key || (p.image && p.source.expired())) {
                p.clear();
                p.id  = id;
                p.key = std::move(key);
                check = true;
            }
            if (p.image || p.key.empty() || !check) continue;
            if (uploaded) {
                pending = true;
                continue;
            }
            auto pixels = GameDb::peekCover(p.key);
            if (!pixels || !thumbnail(*pixels, scaled)) continue;
            uploaded    = true;
            auto *image = new RawImage(scaled.width, scaled.height, scaled.pixels.data());
            if (image->isValid()) {
                p.image  = image;
                p.source = pixels;
            } else {
                delete image;
            }
        }
    }

    RawImage *View::cover(uint64_t id) {
        for (auto &p : posters) {
            if (p.id == id) return p.image;
        }
        return nullptr;
    }

    void View::drawPoster(CVideo *video, RawImage *image, float x, float y, bool focused) {
        const float scale = focused ? 1.0f : 0.9f;
        border.setScaleX(image->getWidth() * scale + (focused ? 10 : 3));
        border.setScaleY(image->getHeight() * scale + (focused ? 10 : 3));
        border.setPosition(x, y);
        border.setAlpha(focused ? 1.0f : 0.36f);
        border.draw(video);
        image->setScale(scale);
        image->setPosition(x, y);
        image->draw(video);
    }
} // namespace Dashboard
