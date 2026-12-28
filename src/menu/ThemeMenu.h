#pragma once

#include "MenuActions.h"
#include "game/Theme.h"

// Keep navigation independent of GUI lifetimes. Each action owns the callbacks
// it needs after the current dialog has closed.
class ThemeMenu {
public:
    using Show = std::function<void(const std::string &, MenuActions, int32_t)>;

    ThemeMenu(Show show, MenuActions::Action back, MenuActions::Action restart)
        : show(std::move(show)), back(std::move(back)), restart(std::move(restart)) {}

    void open(Theme::Id focus = Theme::current(), bool focusTypeface = false) const {
        MenuActions menu;
        menu.back         = back;
        menu.detail       = "Select a theme to preview it";
        int32_t selection = 0;
        for (const auto &choice : choices) {
            if (choice.id == focus) {
                selection = static_cast<int32_t>(menu.size());
            }
            menu.add(
                    label(choice.id), [self = *this, choice] { self.preview(choice, false); }, choice.thumbnail);
        }
        if (focusTypeface) selection = static_cast<int32_t>(menu.size());
        menu.add(std::string("Typeface   ·   ") + Theme::typefaceName(Theme::typeface()), [self = *this] { self.typefaces(); });
        show("Themes", std::move(menu), selection);
    }

private:
    struct Choice {
        Theme::Id id;
        const char *thumbnail;
        const char *grid;
        const char *details;
    };

    static constexpr Choice choices[] = {
            {Theme::Id::Light, "thumb_light.png", "preview_light.png", nullptr},
            {Theme::Id::Dark, "thumb_dark.png", "preview_dark.png", nullptr},
            {Theme::Id::Midnight, "thumb_midnight.png", "preview_midnight.png", "detail_midnight.png"},
            {Theme::Id::Retro90s, "thumb_retro90s.png", "preview_retro90s.png", "detail_retro90s.png"}};

    static std::string label(Theme::Id id) {
        return std::string(Theme::name(id)) + (id == Theme::current() ? "   ·   Active" : "");
    }

    void typefaces() const {
        MenuActions menu;
        menu.back         = [self = *this] { self.open(Theme::current(), true); };
        menu.detail       = "Shared by all users and themes";
        menu.hint         = "Automatic uses your SD font when available";
        int32_t selection = 0;
        for (auto face : {Theme::Typeface::Automatic, Theme::Typeface::Classic, Theme::Typeface::Atkinson}) {
            const bool active = face == Theme::typeface();
            if (active) selection = static_cast<int32_t>(menu.size());
            menu.add(std::string(Theme::typefaceName(face)) + (active ? "   ·   Active" : ""), [self = *this, face] { self.confirmTypeface(face); });
        }
        show("Typeface", std::move(menu), selection);
    }

    void confirmTypeface(Theme::Typeface face) const {
        MenuActions menu;
        menu.back = [self = *this] { self.typefaces(); };
        if (face == Theme::Typeface::Atkinson) {
            menu.detail = "Distinct letterforms for easier reading";
            menu.hint   = "Braille Institute of America   ·   OFL 1.1";
        } else {
            menu.detail = face == Theme::Typeface::Classic ? "Use the original rounded menu font" : "Use your SD font or fall back to Classic";
        }
        const bool active = face == Theme::typeface();
        if (!active) {
            menu.add("Apply and restart menu", [self = *this, face] {
                if (Theme::saveTypeface(face)) {
                    self.restart();
                    return;
                }
                MenuActions error;
                error.detail = "Check that the SD card is writable.";
                error.back   = [self, face] { self.confirmTypeface(face); };
                self.show("Could not save the typeface", std::move(error), 0);
            });
        }
        menu.add(active ? "Back to typefaces" : "Cancel", menu.back);
        show(Theme::typefaceName(face), std::move(menu), active ? 0 : 1);
    }

    void preview(Choice choice, bool details) const {
        MenuActions menu;
        menu.back         = [self = *this, choice] { self.open(choice.id); };
        menu.detail       = details ? "Sample game details" : "Sample game grid";
        menu.illustration = details ? choice.details : choice.grid;
        if (choice.details) {
            menu.add(details ? "Preview game grid" : "Preview game details", [self = *this, choice, details] {
                self.preview(choice, !details);
            });
        }
        if (choice.id != Theme::current()) {
            menu.add("Apply and restart menu", [self = *this, choice, details] {
                self.apply(choice, details);
            });
        }
        show(label(choice.id), std::move(menu), 0);
    }

    void apply(Choice choice, bool details) const {
        if (choice.id == Theme::current()) {
            open(choice.id);
            return;
        }
        if (Theme::save(choice.id)) {
            restart();
            return;
        }
        MenuActions error;
        error.detail = "Check that the SD card is writable.";
        error.back   = [self = *this, choice, details] { self.preview(choice, details); };
        show("Could not save the theme", std::move(error), 0);
    }

    Show show;
    MenuActions::Action back, restart;
};
