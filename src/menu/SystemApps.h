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
    };

    inline constexpr Guide Wii{"Wii Menu and channels", "Select Wii Menu with a Wii Remote.", "The GamePad can display Wii games."};
    inline constexpr Guide User{"Edit user Mii", "Tap your Mii at the upper left.", "Choose Change Mii, OK, then Edit User Mii."};
    inline constexpr Guide Plaza{"WaraWara Plaza", "The animated Miis are on the other screen.", "Press X on the GamePad to swap screens."};
    inline constexpr Guide Discs{"Game discs", "Insert the disc and select its disc icon.", "For a Wii disc, have a Wii Remote ready."};
    constexpr int CANCEL = 1;

    inline MenuActions confirm(Guide guide, MenuActions::Action proceed, MenuActions::Action back) {
        MenuActions menu;
        menu.detail = guide.detail;
        menu.hint   = guide.hint;
        menu.back   = std::move(back);
        menu.add("Open original Wii U Menu once", std::move(proceed));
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
        auto native = [&](SYSTEM_APP_ID app, const char *label) {
            const uint64_t id = _SYSGetSystemApplicationTitleId(app);
            if ((id >> 32) != 0x00050010 || TitleLauncher::appletFor(id) != Applet::None) return;
            const auto found = std::find_if(titles.begin(), titles.end(), [app, id](const auto *game) {
                if (game->titleId != id) return false;
                if (app == SYSTEM_APP_ID_SYSTEM_SETTINGS) return game->appType == MCP_APP_TYPE_SYSTEM_SETTINGS;
                return game->appType == MCP_APP_TYPE_SYSTEM_APPS;
            });
            if (found != titles.end()) menu.add(label, [launch, id] { launch(id); });
        };
        auto original = [&](Guide destination) {
            menu.add(destination.label, [guide, destination] { guide(destination); });
        };
        native(SYSTEM_APP_ID_SYSTEM_SETTINGS, "System Settings");
        native(SYSTEM_APP_ID_MII_MAKER, "Mii Maker");
        original(Wii);
        original(User);
        original(Plaza);
        menu.add("Pair controllers", std::move(pair));
        native(SYSTEM_APP_ID_DAILY_LOG, "Daily Log");
        native(SYSTEM_APP_ID_PARENTAL_CONTROLS, "Parental Controls");
        native(SYSTEM_APP_ID_NOTIFICATIONS, "Notifications");
        original(Discs);
        for (auto applet : {Applet::Downloads, Applet::Friends, Applet::Browser, Applet::Miiverse, Applet::EShop, Applet::TVii}) {
            const auto found = std::find_if(titles.begin(), titles.end(), [applet](const auto *game) {
                return TitleLauncher::appletFor(game->titleId) == applet;
            });
            if (found != titles.end()) {
                menu.add(TitleLauncher::appletName(applet), [launch, id = (*found)->titleId] { launch(id); });
            }
        }
        return menu;
    }
} // namespace SystemApps
