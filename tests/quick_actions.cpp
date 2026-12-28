// Exercise the real Quick menu commands using in-memory presentation and launch
// endpoints. Disk commits and full launch dispatch are tested separately.
#include "menu/MenuActions.h"
#include "menu/QuickMenu.h"
#include "game/Sounds.h"
#include <cassert>
#include <iostream>
#include <map>
#include <numeric>

namespace QuickSettings {
    State prefs;
    bool writable = true;
    bool personal() { return false; }
    const State &get() { return prefs; }
    bool setHints(Hints value) { return writable && (prefs.hints = value, true); }
    bool setMusic(bool value) { return writable && (prefs.music = value, true); }
    bool setEffects(bool value) { return writable && (prefs.effects = value, true); }
    bool setMotion(bool value) { return writable && (prefs.motion = value, true); }
    bool clearRecent() { return writable && (prefs.recent.clear(), true); }
    bool setHistory(bool value) {
        if (!writable) return false;
        prefs.history = value;
        return value || clearRecent();
    }
    bool toggleFavorite(uint64_t id) {
        if (!writable) return false;
        auto &ids = prefs.favorites;
        auto it = std::find(ids.begin(), ids.end(), id);
        if (it == ids.end()) ids.push_back(id);
        else ids.erase(it);
        return true;
    }
}

void Sounds::play(Id id) { assert(id == Id::Page); }
struct CVideo {};
struct GuiTrigger { enum { CHANNEL_1 = 1, BUTTON_A = 2 }; };
struct GuiController {
    int chan = GuiTrigger::CHANNEL_1;
    struct Sample {
        bool touched = false, validPointer = false;
        int buttons_d = 0, x = 0, y = HintTargets::Y;
    } data, lastData;
};

constexpr uint64_t first = 0x0005000011223344ULL;
struct Grid {
    uint64_t selected = first, activated = 0;
    uint32_t version = 1;
    uint32_t getDisplayOrderVersion() const { return version; }
    uint32_t pageCount() const { return QuickMenu::pages(order.size()); }
    std::vector<uint64_t> order{first, first + 1};
    bool isSearching() const { return false; }
    bool canShowHints() const { return selected != 0; }
    uint64_t getSelectedGame() const { return selected; }
    const auto &getDisplayOrder() const { return order; }
    void activateSelection() { activated = selected; }
    void jumpTo(uint64_t id) { selected = id; }
};

struct MainWindow {
    Grid grid;
    bool quickFromSettings = false, badgeWiiRemote = false, gridOnTv = false;
    bool music = true;
    int lastWpadChannel = -1;
    int width = 1280, pendingKeyboardFrames = 0, index = 0;
    std::function<void(const std::string &)> onFolderName;
    QuickMenu::HintTimer hintTimer;
    QuickMenu::VisibleHints visibleHints;
    struct {
        bool available() const { return true; }
        void draw(CVideo *, bool, bool, int, int) {}
    } hints;
    struct {
        uint64_t focus = 0;
        std::map<uint64_t, std::string> titles;
        const std::string *getGameInfo(uint64_t id) { return titles.count(id) ? &titles.at(id) : nullptr; }
        void setFocusTitle(uint64_t id) { focus = id; }
    } gameList;
    uint64_t launch = 0, organized = 0;
    std::string title, notice;
    MenuActions menu;
    Grid *activeGrid() { return &grid; }
    bool dialogActive() const { return !title.empty(); }
    void setGridOnTv(bool value) { gridOnTv = value; }
    void OnFolderMenuRequested(Grid *, uint64_t id) { organized = id; }
    void OnGameLaunchSplashScreen(Grid *, uint64_t id) { launch = id; }
    void openSearchTools() {}
    void drawSearchBar(CVideo *) {}
    bool handleSearchTap(int, int) { return false; }
    void applySearch(const std::string &) {}
    void openSettings() { title = "Settings"; }
    void search() { title = "Search"; }
    void showNotice(std::string text) { notice = std::move(text); }
    void setMusicEnabled(bool enabled) { music = enabled; }
    std::string gridLabel(uint64_t) { return "Duplicate name"; }
    std::string storageLabel(const std::string &storage) { return storage; }
    void openListMenu(std::string heading, MenuActions options, int32_t focus = 0) {
        title = heading;
        menu = std::move(options).page(focus, [this, heading](MenuActions all, int32_t next) {
            openListMenu(heading, std::move(all), next);
        });
        index = focus;
    }
    // Release the old menu before running the callback, including Back.
    void pick(const std::string &prefix) {
        MenuActions::Action action;
        if (prefix.empty()) action = std::move(menu.back);
        else {
            for (size_t i = 0; i < menu.size(); ++i) {
                if (menu.label(i).find(prefix) == 0) {
                    action = menu.take(i);
                    break;
                }
            }
        }
        assert(action);
        title.clear();
        menu = {};
        action();
    }
    using GridSnapshot = std::shared_ptr<const std::vector<uint64_t>>;
    void openQuickMenu(bool);
    void openSavedTitles(bool, uint64_t = 0);
    void openSavedTitle(bool, uint64_t);
    void changeFavorite(uint64_t, MenuActions::Action);
    void openPreferences(int32_t = 0);
    void confirmHistoryChange(bool);
    void choosePage(GridSnapshot, int32_t = -1);
    void jumpToPage(const std::vector<uint64_t> &, size_t);
    void jumpToId(uint64_t);
    void drawHints(CVideo *);
    bool handleGridTap(const GuiController &);
};

#define _MAIN_WINDOW_H_
#include "menu/QuickMenu.cpp"

static void savedTitles() {
    MainWindow w;
    w.openQuickMenu(true); // entered through ZL settings
    w.grid.selected = first + 1;
    w.pick("Add to favorites");
    assert(QuickSettings::get().favorites == std::vector<uint64_t>{first});
    w.pick("Add to favorites");
    w.gameList.titles[first + 1] = "Console";
    w.pick("Favorites");
    w.pick("Missing");
    assert(w.menu.detail == titleIdText(first) && w.menu.label(0) == "Check again" && !w.launch);
    w.gameList.titles[first] = "USB";
    w.pick("Check again");
    assert(w.menu.hint == "USB");
    std::reverse(w.grid.order.begin(), w.grid.order.end());
    w.pick("Start");
    assert(w.launch == first && w.grid.selected == first + 1);

    w.openQuickMenu(true);
    w.pick("Favorites");
    w.pick("Console");
    w.pick("Remove from favorites");
    assert(w.title == "Favorites" && w.menu.size() == 1);
    w.pick("");
    w.pick("");
    assert(w.title == "Settings");
}

static void previousGame() {
    MainWindow w;
    auto &state = QuickSettings::prefs;
    state.history = true;
    state.recent = {first, first + 1, 0x0005000F11223344ULL, first + 2};
    w.gameList.titles[first] = "USB";
    w.gameList.titles[0x0005000F11223344ULL] = "SD";
    w.gameList.titles[first + 2] = "Console";
    w.openQuickMenu(false);
    // A late entry with a duplicate label must never hijack the shortcut.
    w.gameList.titles[first + 1] = "USB";
    w.pick("Previous game");
    assert(!w.launch && w.menu.detail == titleIdText(first + 2));
    w.pick("Start");
    assert(w.launch == first + 2);
    w.openQuickMenu(false);
    w.gameList.titles.erase(first + 1);
    w.pick("Previous game");
    assert(w.menu.label(0) == "Check again");
    state.history = false;
    w.openQuickMenu(false);
    for (auto &label : w.menu.labels()) assert(label.find("Previous game") == std::string::npos);
    state.recent.clear();
    state.history = true;
}

static void preferences() {
    MainWindow w;
    auto &state = QuickSettings::prefs;
    state.recent = {first + 1};
    w.openQuickMenu(false); // direct ZR entry
    assert(!w.menu.back);
    w.pick("Menu preferences");
    w.pick("Button hints");
    assert(state.hints == QuickSettings::Hints::Always);
    w.pick("Menu music");
    w.pick("Sound effects");
    w.pick("Grid animation");
    assert(!w.music && !state.music && !state.effects && !state.motion && w.index == 3);
    w.pick("Recent launches");
    assert(w.menu.label(w.index) == "Cancel");
    w.pick("Cancel");
    assert(state.history && state.recent.size() == 1);
    w.pick("Recent launches");
    w.pick("Clear and turn off");
    assert(!state.history && state.recent.empty() && state.favorites.size() == 1);
    QuickSettings::writable = false;
    w.pick("Menu music");
    assert(!w.music && !state.music && !w.notice.empty());
    QuickSettings::writable = true;
    w.openQuickMenu(false);
    w.pick("Search library");
    assert(w.pendingKeyboardFrames > 0);
}

static void tapsAndPages() {
    MainWindow w;
    GuiController touch;
    touch.data = {true, true, 0, 222, HintTargets::Y};
    w.drawHints(nullptr);
    w.grid.selected++;
    assert(!w.handleGridTap(touch));
    w.drawHints(nullptr);
    touch.lastData.touched = true;
    assert(!w.handleGridTap(touch));
    touch.lastData.touched = false;
    touch.data.validPointer = false;
    assert(!w.handleGridTap(touch));
    touch.data.validPointer = true;
    assert(w.handleGridTap(touch) && w.title == "Quick menu" && !w.menu.back);
    w.pick("Search library");
    w.gridOnTv = w.badgeWiiRemote = true;
    w.grid.order.resize(301);
    std::iota(w.grid.order.begin(), w.grid.order.end(), first);
    w.drawHints(nullptr);
    assert(!w.handleGridTap(touch));
    GuiController pointer;
    pointer.chan = 2;
    pointer.data = {false, true, GuiTrigger::BUTTON_A, 0, HintTargets::Y};
    assert(w.handleGridTap(pointer) && w.title == "Choose a page range");
    w.pick("19 - 21");
    w.grid.order.insert(w.grid.order.begin(), first + 500);
    w.pick("21 ");
    assert(!w.gameList.focus && !w.notice.empty());
    assert(w.handleGridTap(pointer));
    w.pick("19 - 21");
    w.pick("21 ");
    assert(w.gameList.focus == first + 299 && w.grid.selected == w.gameList.focus);
    pointer.data.y = PageDots::Y;
    ++w.grid.version;
    assert(!w.handleGridTap(pointer));
    w.drawHints(nullptr);
    assert(w.handleGridTap(pointer) && w.gameList.focus == w.grid.order.at(150));
}

int main() {
    savedTitles();
    previousGame();
    preferences();
    tapsAndPages();
    std::cout << "Quick actions PASS (menu callbacks, late USB, stable IDs, preferences, taps and pages)\n";
}
