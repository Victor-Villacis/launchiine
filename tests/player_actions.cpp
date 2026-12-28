// Run the production player dialogs against in-memory console services.
// Keep WPAD decoding and persistence in their own lower-level tests.
#include "game/PlayStats.h"
#include "game/QuickSettings.h"
#include "game/TitleId.h"
#include "menu/MenuActions.h"
#include "system/ControllerLabels.h"
#include <cassert>
#include <fstream>
#include <iostream>

constexpr uint64_t game = 0x0005000011223300ULL, app = 0x0005000F11223300ULL;
struct Title {
    uint64_t titleId;
    std::string name;
    bool usb;
};
bool isUsbTitle(const Title &t) { return t.usb; }
const char *storageLabel(const Title &t) { return t.usb ? "USB" : "Console"; }

namespace QuickSettings {
    State state;
    bool enabled = false, available = true;
    bool personal() { return enabled; }
    bool canPersonalize() { return available; }
    bool usesSharedStore() { return !enabled; }
    const State &get() { return state; }
    bool setLayout(Layout layout) { state.layout = layout; return true; }
    bool setFirstRow(FirstRow first) { state.firstRow = first; return true; }
    bool setPersonal(bool value) { enabled = value; return true; }
}
namespace PlayStats {
    std::optional<std::vector<Entry>> records;
    std::optional<std::vector<Entry>> mostPlayed() { return records; }
    std::optional<Entry> forTitle(uint64_t id) {
        if (records) for (auto e : *records) if (e.id == id) return e;
        return std::nullopt;
    }
}
namespace Controllers {
    Device devices[5];
    const Device &get(int channel) { return devices[channel + 1]; }
    const std::string &bloopairStatus() { static const std::string text = "Bloopair"; return text; }
    void activate(int channel) { assert(channel == -1); }
    void refresh() {}
}
bool paired = false;
void SYSSwitchToSyncControllerOnHBM() { paired = true; }

struct GuiTrigger {
    enum { CHANNEL_1 = 1, BUTTON_A = 1, BUTTON_B = 2, BUTTON_X = 4, BUTTON_Y = 8,
           BUTTON_ZL = 16, BUTTON_ZR = 32, BUTTON_PLUS = 64, BUTTON_L = 128, BUTTON_R = 256, BUTTON_MINUS = 512 };
};
struct GuiController {
    int chan = 2, chanIdx = 1;
    struct Sample { uint32_t buttons_h = 0, buttons_d = 0; bool touched = false; } data, lastData;
};
struct MainWindow {
    struct Grid {
        std::string filter;
        void setFilter(std::string f) { filter = f; }
        uint64_t getSelectedGame() const { return game; }
    } drc, tv;
    Grid *currentDrcFrame = &drc, *currentTvFrame = &tv;
    Grid *activeGrid() { return &drc; }
    struct {
        std::vector<Title *> titles;
        const auto &snapshot() const { return titles; }
        void setFocusTitle(uint64_t id) { assert(id == game); }
        bool getGameInfo(uint64_t id) const { return id == game; }
    } gameList;
    struct Dialog {
        std::string text;
        void setDetail(const char *value) { text = value; }
    } dialog, *listMenu = &dialog;
    MenuActions menu;
    int32_t focus = 0, testingChannel = -2;
    uint64_t launched = 0;
    std::string title;
    void openListMenu(std::string name, MenuActions items, int32_t index = 0) {
        title = name;
        focus = index;
        menu = std::move(items).page(focus, [this, name](MenuActions more, int32_t row) {
            openListMenu(name, std::move(more), row);
        });
        assert(focus >= 0 && size_t(focus) < menu.size());
    }
    void invoke(MenuActions::Action action) {
        assert(action);
        menu = {};
        testingChannel = -2;
        action();
    }
    void pick(const std::string &part) {
        for (size_t i = 0; i < menu.size(); ++i)
            if (menu.label(i).find(part) != std::string::npos) return invoke(menu.take(i));
        assert(false);
    }
    void OnListMenuCancelled(Dialog *) { invoke(std::move(menu.back)); }
    void OnGameLaunchSplashScreen(void *, uint64_t id) { launched = id; }
    void openLibraryTools() { title = "Library"; }
    void openSettings() {}
    void openLauncherUpdates() {}
    void openUsbStatus(MenuActions::Action) {}
    void showNotice(std::string) { assert(false); }
    void setMusicEnabled(bool) {}
    void refreshFolderViews(const std::vector<uint64_t> &ids, std::string) { assert(ids.at(0) == game); }
    std::string gridLabel(uint64_t id) { return titleIdText(id); }
    void openDashboardSettings(int32_t focus = 0);
    void confirmProfile();
    void openPlatforms(MenuActions::Action back);
    void openSystemDashboard();
    void openStatistics();
    void openGameStatistics(uint64_t);
    void openPluginFiles();
    void openControllerCenter();
    void openController(int);
    bool testControllerInput(const GuiController &);
};
#define _MAIN_WINDOW_H_
#include "menu/PlayerMenus.cpp"

int main() {
    MainWindow w;
    Title a{game, "USB game", true}, b{game + 1, "Internal", false};
    Title c{app, "Koopair", false}, d{0x0005000C11223300ULL, "DLC", true};
    w.gameList.titles = {&a, &b, &c, &d};
    for (bool available : {false, true}) {
        QuickSettings::available = available;
        w.openDashboardSettings();
        w.pick("Browse by platform");
        w.OnListMenuCancelled(w.listMenu);
        assert(w.menu.label(w.focus) == "Browse by platform");
        w.pick("Browse by platform");
        w.pick("Next");
        w.pick("Super NES");
        assert(w.drc.filter == "@snes" && w.tv.filter == "@snes");
    }
    w.openDashboardSettings();
    w.pick("Use my own library");
    w.pick(w.menu.label(w.focus));
    assert(!QuickSettings::personal());
    w.pick("Use my own library");
    w.pick("Use personal settings");
    assert(QuickSettings::personal());
    w.pick("Rows");
    assert(QuickSettings::get().layout == QuickSettings::Layout::Rows);

    w.openSystemDashboard();
    assert(w.menu.detail == "USB 1   ·   Console 1   ·   SD apps 1");
    w.pick("Play activity");
    assert(w.menu.hint == "Playtime service unavailable");
    PlayStats::records = std::vector<PlayStats::Entry>{{game, 125, 3}};
    w.pick("Check again");
    w.pick("2h 5m");
    assert(w.menu.detail.find("Play count 3") != std::string::npos && !w.launched);
    w.pick("Start game");
    assert(w.launched == game);

    const std::string dir = "fs:/vol/external01/wiiu/environments/aroma/plugins/";
    assert(FileIO::ensureDirectory(dir));
    for (auto name : {"a.wps", "x.off", "z.wps", ".ignored.wps"}) std::ofstream(dir + name) << "test";
    w.openSystemDashboard();
    w.pick("Aroma plugin files");
    assert(w.menu.size() == 2 && w.menu.label(0) == "a.wps" && w.menu.label(1) == "z.wps");
    w.OnListMenuCancelled(w.listMenu);
    auto &pad = Controllers::devices[1];
    pad.connected = true;
    Controllers::identify(pad, Controllers::Model::DualSense, nullptr, 0);
    w.pick("Controller Center");
    w.pick("P1  DualSense");
    w.pick("Test buttons");
    GuiController input;
    input.data.buttons_h = input.data.buttons_d = GuiTrigger::BUTTON_A;
    assert(w.testControllerInput(input) && w.dialog.text.find("Circle") != std::string::npos);
    input.data.buttons_h |= GuiTrigger::BUTTON_B;
    assert(w.testControllerInput(input) && w.testingChannel == -2);
    pad.labels[0] = "?";
    w.pick("Test buttons");
    input.data.buttons_h = input.data.buttons_d = GuiTrigger::BUTTON_B;
    assert(w.testControllerInput(input) && w.testingChannel == -2);
    w.openControllerCenter();
    pad.connected = false;
    w.pick("P1  DualSense");
    assert(w.title == "Controller Center");
    w.pick("Edit mappings in Koopair");
    assert(w.launched == app);
    w.openControllerCenter();
    w.pick("Pair Bluetooth");
    assert(paired);
    std::cout << "PASS player dialogs, profiles, filters, activity, inventory and controller transitions\n";
}
