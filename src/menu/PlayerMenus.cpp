#include "MainWindow.h"
#include "PluginMenu.h"
#include "common/common.h"
#include "game/PlayStats.h"
#include "gui/GamePicker.h"
#include "gui/SearchUi.h"
#include "system/Controllers.h"
#include "system/DashboardStatus.h"
#include "system/StartupHealth.h"
#include <cstring>
#include <sysapp/switch.h>

namespace {
    using Controllers::Button;
    using QuickSettings::FirstRow;
    using QuickSettings::Layout;
    const char *layoutName(Layout layout) {
        if (layout == Layout::Rows) return "Rows";
        if (layout == Layout::Covers) return "Covers";
        return "Classic";
    }
    const char *rowName(FirstRow row) {
        if (row == FirstRow::Favorites) return "Favorites";
        if (row == FirstRow::Recent) return "Recent";
        return "Library";
    }

    std::string duration(uint32_t minutes) {
        return std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "m";
    }

    std::string channelName(int channel) {
        return channel == -1 ? "GamePad" : "P" + std::to_string(channel + 1) + "  " + Controllers::get(channel).name;
    }
} // namespace

void MainWindow::openDashboardSettings(int32_t focus) {
    const auto &prefs = QuickSettings::get();
    MenuActions menu;
    menu.back   = [this] { openLibraryTools(); };
    menu.detail = QuickSettings::personal() ? "My library · personal settings" : "Shared library · all users";
    menu.hint   = "Rows use favorites, recent launches and library";
    if (!QuickSettings::personal() && !QuickSettings::usesSharedStore()) {
        menu.detail = "Temporary settings · read only";
        menu.hint   = StartupHealth::session().recovering() ? "Recovery mode preserves your preferences" : "Check the library settings file";
    }
    for (const auto layout : {Layout::Classic, Layout::Rows, Layout::Covers}) {
        menu.add(std::string(prefs.layout == layout ? "Current   ·   " : "") + layoutName(layout), [this, layout] {
            if (!QuickSettings::setLayout(layout)) return showNotice("Could not save layout");
            refreshFolderViews({activeGrid()->getSelectedGame()}, std::string(layoutName(layout)) + " layout");
        });
    }
    menu.add(std::string("First row   ·   ") + rowName(prefs.firstRow), [this, first = prefs.firstRow] {
        const auto next = first == FirstRow::Favorites && QuickSettings::get().history ? FirstRow::Recent : first == FirstRow::Library ? FirstRow::Favorites
                                                                                                                                       : FirstRow::Library;
        if (!QuickSettings::setFirstRow(next)) return showNotice("Could not save row order");
        refreshFolderViews({activeGrid()->getSelectedGame()}, "Row order saved");
        openDashboardSettings(3);
    });
    if (QuickSettings::canPersonalize()) {
        menu.add(QuickSettings::personal() ? "Switch to shared library" : "Use my own library", [this] { confirmProfile(); });
    }
    menu.add("Browse by platform", [this, row = menu.size()] {
        openPlatforms([this, row] { openDashboardSettings(static_cast<int32_t>(row)); });
    });
    openListMenu("Dashboard layout", std::move(menu), focus);
}

void MainWindow::confirmProfile() {
    const bool personal = !QuickSettings::personal();
    MenuActions menu;
    menu.back   = [this] { openDashboardSettings(4); };
    menu.detail = personal ? "Separate favorites, history and preferences" : "Your personal lists will be kept";
    menu.hint   = "Games, folders and saves stay in place";
    menu.add(personal ? "Use personal settings" : "Use shared settings", [this, personal] {
        if (!QuickSettings::setPersonal(personal)) return showNotice("Could not switch library");
        resetStartupFocus();
        applySearch("");
        if (!QuickSettings::get().pinnedSearch.empty()) applySearch(QuickSettings::get().pinnedSearch);
        setMusicEnabled(QuickSettings::get().music);
        refreshFolderViews({activeGrid()->getSelectedGame()}, personal ? "Personal library" : "Shared library");
        openDashboardSettings(4);
    });
    menu.add("Cancel", menu.back);
    openListMenu("Change library for this user?", std::move(menu), 1);
}

void MainWindow::openPlatforms(MenuActions::Action back) {
    MenuActions menu;
    menu.back   = std::move(back);
    menu.detail = "Installed games and Aroma apps";
    menu.hint   = "Product codes can reflect an inject's base";
    for (const auto &scope : SearchUi::scopes) {
        menu.add(scope.name, [this, tag = scope.tag] { applySearch(tag); });
    }
    openListMenu("Browse by platform", std::move(menu));
}

void MainWindow::openStatistics() {
    MenuActions menu;
    menu.back     = [this] { openSystemDashboard(); };
    const auto id = activeGrid()->getSelectedGame();
    menu.detail   = "Current user · Wii U activity records";
    menu.hint     = "Most played · up to ten titles";
    if (isCatalogTitleId(id)) {
        menu.add("Selected   ·   " + gridLabel(id), [this, id] { openGameStatistics(id); });
    }
    const auto top = PlayStats::mostPlayed();
    if (!top || top->empty()) {
        menu.hint = top ? "No game records yet" : "Playtime service unavailable";
        menu.add("Check again", [this] { openStatistics(); });
    } else {
        for (const auto &item : *top) {
            menu.add(duration(item.minutes) + "   ·   " + gridLabel(item.id), [this, game = item.id] { openGameStatistics(game); });
        }
    }
    openListMenu("Play activity", std::move(menu));
}

void MainWindow::openGameStatistics(uint64_t id) {
    MenuActions menu;
    menu.back   = [this] { openStatistics(); };
    auto record = PlayStats::forTitle(id);
    menu.detail = record ? duration(record->minutes) + "   ·   Play count " + std::to_string(record->timesPlayed) : "No activity data available";
    menu.hint   = titleIdText(id);
    if (gameList.getGameInfo(id)) menu.add("Start game", [this, id] { OnGameLaunchSplashScreen(nullptr, id); });
    menu.add("All activity", menu.back);
    openListMenu(gridLabel(id), std::move(menu));
}

void MainWindow::openSystemDashboard() {
    Controllers::activate(-1);
    size_t usb = 0, internal = 0, apps = 0;
    for (const auto *game : gameList.snapshot()) {
        if (isHomebrewTitle(game->titleId)) ++apps;
        else if (isCatalogTitleId(game->titleId)) {
            if (isUsbTitle(*game)) ++usb;
            else if (!std::strcmp(storageLabel(*game), "Console"))
                ++internal;
        }
    }
    MenuActions menu;
    menu.back   = [this] { openSettings(); };
    menu.detail = "USB " + std::to_string(usb) + "   ·   Console " + std::to_string(internal) + "   ·   SD apps " + std::to_string(apps);
    menu.hint   = "GamePad " + Controllers::get(-1).battery + " · " + DashboardStatus::network();
    menu.add("Controller Center", [this] { openControllerCenter(); });
    menu.add("Play activity", [this] { openStatistics(); });
    menu.add("Storage and free space", [this] {
        const auto status  = gameList.usbStatus();
        const bool mounted = !status.scanFailed() && status.volume == UsbStatus::Volume::Mount;
        const auto space   = DashboardStatus::freeSpace(status);
        MenuActions storage;
        storage.back   = [this] { openSystemDashboard(); };
        storage.detail = mounted ? "USB   ·   " + DashboardStatus::format(space.usb) : status.scanFailed() ? "USB scan failed"
                                                                                                           : status.volumeLabel();
        storage.hint   = "Console " + DashboardStatus::format(space.console) + "   ·   SD " + DashboardStatus::format(space.sd);
        storage.add("USB scan details", [this] { openUsbStatus([this] { openSystemDashboard(); }); });
        storage.add("System dashboard", storage.back);
        openListMenu("Available space", std::move(storage));
    });
    menu.add("Aroma plugin files", [this] { openPluginFiles(); });
    menu.add("Launchiine updates", [this] { openLauncherUpdates(); });
    menu.add("Refresh", [this] { openSystemDashboard(); });
    // Keep the longer battery and network fallback strings readable together.
    const std::string heading = StartupHealth::session().recovering() ? "System · recovery mode" : "System dashboard";
    openListMenu(heading + " · " + DashboardStatus::clock(), std::move(menu));
}

void MainWindow::openPluginFiles() {
    PluginMenu plugins([this](const std::string &name, MenuActions menu, int32_t focus) { openListMenu(name, std::move(menu), focus); }, [this] { openSystemDashboard(); }, StartupHealth::session().recovering());
    plugins.open();
}

void MainWindow::openControllerCenter(MenuActions::Action back) {
    Controllers::refresh();
    MenuActions menu;
    if (!back) back = [this] { openSystemDashboard(); };
    menu.back   = back;
    menu.detail = Controllers::bloopairStatus();
    menu.hint   = "Pair a controller or select one to test";
    auto pair   = [this, back](bool bluetooth) {
        // HOME pairing suspends this menu. Prepare a return screen first.
        // The pinned WUT call returns void, so refresh only on user action.
        auto refresh = [this, back] { openControllerCenter(back); };
        MenuActions sync;
        sync.back   = refresh;
        sync.detail = bluetooth ? "Bloopair · Put the pad in pairing mode" : "Press SYNC on the Wii Remote or Pro pad";
        sync.hint   = "No pairing screen? Press SYNC on the Wii U";
        sync.add("Refresh connected devices", refresh);
        sync.add("Pairing tips", [this, refresh, bluetooth] {
            MenuActions tips;
            tips.back   = refresh;
            tips.detail = bluetooth ? "Check Bloopair in Controller Center" : "Use the red SYNC button on the remote";
            tips.hint   = bluetooth ? "DualShock 3 needs USB pairing in Koopair" : "One steady light shows the player number";
            tips.add("Refresh connected devices", refresh);
            openListMenu(bluetooth ? "Bluetooth pairing" : "Wii Remote pairing", std::move(tips));
          });
        openListMenu(bluetooth ? "Bluetooth controller" : "Wii Remote or Wii U Pro", std::move(sync));
        SYSSwitchToSyncControllerOnHBM();
    };
    menu.add("Pair Wii Remote or Wii U Pro", [pair] { pair(false); });
    menu.add("Pair Bluetooth controller", [pair] { pair(true); });
    for (int channel = -1; channel < 4; ++channel) {
        const auto &device = Controllers::get(channel);
        if (!device.connected) continue;
        menu.add(channelName(channel) + "   ·   " + device.battery, [this, channel, back] { openController(channel, back); });
    }
    for (const auto *game : gameList.snapshot()) {
        if (isHomebrewTitle(game->titleId) && GamePicker::normalizeForSearch(game->name) == " koopair ") {
            menu.add("Edit mappings in Koopair", [this, id = game->titleId] { OnGameLaunchSplashScreen(nullptr, id); });
            break;
        }
    }
    menu.add("Refresh connected devices", [this, back] { openControllerCenter(back); });
    openListMenu("Controller Center", std::move(menu));
}

void MainWindow::openController(int channel, MenuActions::Action back) {
    const auto &device = Controllers::get(channel);
    if (!device.connected) return openControllerCenter(back);
    MenuActions menu;
    menu.back        = [this, back] { openControllerCenter(back); };
    menu.detail      = device.battery + "   ·   " + device.source;
    menu.hint        = std::string("Start  ") + device.key(Button::A) + "    Back  " + device.key(Button::B);
    auto testButtons = [this, channel, back] {
        MenuActions test;
        test.detail     = "Press a button on this controller";
        const auto &pad = Controllers::get(channel);
        if (!pad.connected) return openControllerCenter(back);
        test.hint = pad.hasExitChord() ? std::string("Hold ") + pad.key(Button::A) + " and " + pad.key(Button::B) + " or tap to exit"
                                       : "Tap GamePad or use Start or Back to exit";
        test.back = [this, channel, back] { openController(channel, back); };
        test.add("Finish test", test.back);
        openListMenu(channelName(channel), std::move(test));
        testingChannel = channel;
    };
    menu.add("Test buttons", testButtons);
    menu.add(std::string("Swap  ") + device.key(Button::X) + "    Organize  " + device.key(Button::Y), testButtons);
    menu.add(std::string("Pages  ") + device.key(Button::L) + "  /  " + device.key(Button::R), testButtons);
    if (!device.remote) {
        menu.add(std::string("Settings  ") + device.key(Button::ZL) + "    Quick  " + device.key(Button::ZR), testButtons);
    }
    openListMenu(channelName(channel), std::move(menu));
}

bool MainWindow::testControllerInput(const GuiController &controller) {
    if (!listMenu || testingChannel == -2) return false;
    const auto buttons = controller.data.buttons_h;
    const auto pair    = GuiTrigger::BUTTON_A | GuiTrigger::BUTTON_B;
    if ((buttons & pair) == pair || (controller.data.touched && !controller.lastData.touched)) {
        OnListMenuCancelled(listMenu);
        return true;
    }
    const int channel = controller.chan & GuiTrigger::CHANNEL_1 ? -1 : controller.chanIdx - 1;
    if (channel != testingChannel) return false;
    if (!controller.data.buttons_d) return true;
    const auto &device = Controllers::get(channel);
    // A custom map can remove one half of the standard A+B exit chord.
    if (!device.hasExitChord() && (controller.data.buttons_d & pair)) {
        OnListMenuCancelled(listMenu);
        return true;
    }
    static constexpr uint32_t masks[] = {GuiTrigger::BUTTON_A, GuiTrigger::BUTTON_B, GuiTrigger::BUTTON_X, GuiTrigger::BUTTON_Y,
                                         GuiTrigger::BUTTON_ZL, GuiTrigger::BUTTON_ZR, GuiTrigger::BUTTON_PLUS, GuiTrigger::BUTTON_L, GuiTrigger::BUTTON_R, GuiTrigger::BUTTON_MINUS};
    static_assert(sizeof(masks) / sizeof(masks[0]) == Controllers::NINTENDO.size());
    std::string label;
    for (size_t i = 0; i < Controllers::NINTENDO.size(); ++i) {
        if (buttons & masks[i]) {
            if (!label.empty()) label += "   ";
            label += std::string(device.key(static_cast<Button>(i))) + "  =  " + Controllers::NINTENDO[i];
        }
    }
    if (label.empty()) label = "Direction or stick input";
    listMenu->setDetail(label.c_str());
    return true;
}
