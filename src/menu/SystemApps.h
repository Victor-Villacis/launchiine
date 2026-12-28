#pragma once

#include "MenuActions.h"
#include "game/TitleLauncher.h"
#include <algorithm>
#include <sysapp/title.h>

namespace SystemApps {
    // These destinations belong to Nintendo's menu. Opening a guide must
    // never trigger the helper's one-time handoff until the player agrees.
    struct Guide {
        const char *label;
        const char *detail;
        const char *hint;
        uint64_t settings    = 0;
        bool informationOnly = false;

        int32_t initialRow() const { return informationOnly ? 0 : 1; } // Back or Cancel
    };

    inline constexpr Guide Wii{"Wii Menu and channels", "Select Wii Menu with a Wii Remote.", "The GamePad can display Wii games."};
    inline constexpr Guide User{"Edit user Mii", "Tap your Mii at the upper left.", "Choose Change Mii, OK, then Edit User Mii."};
    inline constexpr Guide Plaza{"WaraWara Plaza", "The animated Miis are on the other screen.", "Press X on the GamePad to swap screens."};
    inline constexpr Guide Discs{"Game discs", "Insert the disc and select its disc icon.", "For a Wii disc, have a Wii Remote ready."};
    inline constexpr Guide Data{"Data Management", "In System Settings, open Data Management.", "Review free space before moving anything."};
    inline constexpr Guide QuickStart{"GamePad Quick Start", "In System Settings, open Power Settings.", "Choose Quick Start Menu."};
    inline constexpr Guide Accounts{"Account settings", "Select the Mii in the upper left.", "Choose the user settings you need."};
    inline constexpr Guide Home{"Nintendo HOME Menu", "Press HOME on your controller.", "Software can restrict access to HOME.", 0, true};

    inline MenuActions confirm(Guide guide, std::function<void(uint64_t)> launch, MenuActions::Action original, MenuActions::Action back) {
        MenuActions menu;
        menu.detail = guide.detail;
        menu.hint   = guide.hint;
        menu.back   = std::move(back);
        if (guide.informationOnly) {
            menu.add("Back", menu.back);
            return menu;
        }
        if (guide.settings) {
            menu.add("Open System Settings", [launch = std::move(launch), id = guide.settings] { launch(id); });
        } else {
            menu.add("Open original Wii U Menu once", std::move(original));
        }
        menu.add("Cancel", menu.back);
        return menu;
    }

    // Resolve IDs for this console only when the menu opens. Never trust an
    // app type or localized name alone. Aroma apps can share system app types.
    template<typename Titles>
    MenuActions build(const Titles &titles, std::function<void(uint64_t)> launch,
                      std::function<void(Guide)> guide, MenuActions::Action pair) {
        using TitleLauncher::Applet;
        MenuActions menu;
        uint64_t settings = 0;
        auto native       = [&](SYSTEM_APP_ID app, const char *label) {
            const uint64_t id = _SYSGetSystemApplicationTitleId(app);
            if ((id >> 32) != 0x00050010 || TitleLauncher::appletFor(id) != Applet::None) return;
            const auto found = std::find_if(titles.begin(), titles.end(), [app, id](const auto *game) {
                if (game->titleId != id) return false;
                if (app == SYSTEM_APP_ID_SYSTEM_SETTINGS) return game->appType == MCP_APP_TYPE_SYSTEM_SETTINGS;
                return game->appType == MCP_APP_TYPE_SYSTEM_APPS;
                  });
            if (found == titles.end()) return;
            if (app == SYSTEM_APP_ID_SYSTEM_SETTINGS) settings = id;
            menu.add(label, [launch, id] { launch(id); });
        };
        auto guided = [&](Guide destination) {
            menu.add(destination.label, [guide, destination] { guide(destination); });
        };
        native(SYSTEM_APP_ID_SYSTEM_SETTINGS, "System Settings");
        native(SYSTEM_APP_ID_MII_MAKER, "Mii Maker");
        guided(Wii);
        guided(User);
        guided(Plaza);
        menu.add("Pair controllers", std::move(pair));
        native(SYSTEM_APP_ID_DAILY_LOG, "Daily Log");
        native(SYSTEM_APP_ID_PARENTAL_CONTROLS, "Parental Controls");
        native(SYSTEM_APP_ID_NOTIFICATIONS, "Notifications");
        guided(Discs);
        for (auto applet : {Applet::Downloads, Applet::Friends, Applet::Browser, Applet::Miiverse, Applet::EShop, Applet::TVii}) {
            const auto found = std::find_if(titles.begin(), titles.end(), [applet](const auto *game) {
                return TitleLauncher::appletFor(game->titleId) == applet;
            });
            if (found != titles.end()) {
                menu.add(TitleLauncher::appletName(applet), [launch, id = (*found)->titleId] { launch(id); });
            }
        }
        for (auto destination : {Data, QuickStart}) {
            destination.settings = settings;
            guided(destination);
        }
        guided(Accounts);
        guided(Home);
        return menu;
    }
} // namespace SystemApps
