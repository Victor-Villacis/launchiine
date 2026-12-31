// Run the production player dialogs against in-memory console services.
// Keep WPAD decoding and persistence in their own lower-level tests.
#include "game/PlayStats.h"
#include "game/UsbStatus.h"
#include "gui/SearchUi.h"
#include "game/QuickSettings.h"
#include "game/TitleId.h"
#include "menu/MenuActions.h"
#include "system/ControllerLabels.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>

// Resolve only the official read-only WUPS exports. A mutating lookup fails
// the test, even if the returned function pointer is never called.
using OSDynLoad_Module = void *;
constexpr int OS_DYNLOAD_OK = 0;
int OSDynLoad_Acquire(const char *, OSDynLoad_Module *);
void OSDynLoad_Release(OSDynLoad_Module);
int OSDynLoad_FindExport(OSDynLoad_Module, bool, const char *, void **);
#include "system/AromaPlugins.cpp"

namespace FakeWups {
    bool available = false, queued = true;
    uint32_t level = 3, format = 2, total = 7, acquired = 0, open = 0, reads = 0;
    std::string missing;
    uint32_t version(uint32_t *value) { *value = level; return 0; }
    uint32_t pending(bool *value) { *value = queued; return 0; }
    uint32_t count(uint32_t *value) { *value = total; return 0; }
    uint32_t list(uint32_t *handles, uint32_t capacity, uint32_t *written, uint32_t *layout) {
        assert(capacity <= 128 && capacity <= total);
        for (uint32_t i = 0; i < capacity; ++i) handles[i] = capacity - i;
        *written = capacity;
        *layout = format;
        return 0;
    }
    uint32_t metadata(const uint32_t *handle, AromaPlugins::MetadataV2 *info, uint32_t size) {
        assert(size == 1);
        ++reads;
        info->format = 2;
        std::snprintf(info->name, sizeof(info->name), "Plugin %03u", *handle);
        std::strcpy(info->version, "v1.2");
        std::strcpy(info->author, "Álex\r\nSmith");
        std::strcpy(info->description, "Example\xFF");
        if (*handle == 8) std::memset(info->name, 'B', sizeof(info->name));
        if (*handle == 9) info->format = 3;
        return *handle == 10;
    }
}
int OSDynLoad_Acquire(const char *name, OSDynLoad_Module *handle) {
    assert(std::string(name) == "homebrew_wupsbackend" && !FakeWups::open);
    ++FakeWups::acquired;
    if (!FakeWups::available) return -1;
    ++FakeWups::open;
    *handle = &FakeWups::open;
    return 0;
}
void OSDynLoad_Release(OSDynLoad_Module handle) {
    assert(handle == &FakeWups::open && FakeWups::open == 1);
    --FakeWups::open;
}
int OSDynLoad_FindExport(OSDynLoad_Module handle, bool data, const char *symbol, void **out) {
    assert(!data && handle == &FakeWups::open && FakeWups::open == 1);
    const std::string name(symbol);
    if (name == FakeWups::missing) return -1;
    if (name == "WUPSGetAPIVersion") *out = reinterpret_cast<void *>(&FakeWups::version);
    else if (name == "WUPSWillReloadPluginsOnNextLaunch") *out = reinterpret_cast<void *>(&FakeWups::pending);
    else if (name == "WUPSGetNumberOfLoadedPlugins") *out = reinterpret_cast<void *>(&FakeWups::count);
    else if (name == "WUPSGetLoadedPlugins") *out = reinterpret_cast<void *>(&FakeWups::list);
    else if (name == "WUPSGetMetaInformation") *out = reinterpret_cast<void *>(&FakeWups::metadata);
    else assert(false);
    return 0;
}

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
    bool setPinnedSearch(const std::string &text) { state.pinnedSearch = text; return true; }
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
    unsigned refreshes = 0;
    const Device &get(int channel) { return devices[channel + 1]; }
    const std::string &bloopairStatus() { static const std::string text = "Bloopair"; return text; }
    void activate(int channel) { assert(channel == -1); }
    void refresh() { ++refreshes; }
}
// Service doubles only. The dashboard reads a snapshot, without connecting
// or touching a real path. Failures must leave the other fields usable.
struct OSCalendarTime {
    int tm_hour, tm_min;
} calendar{8, 5};
int OSGetTime() { return 0; }
void OSTicksToCalendarTime(int, OSCalendarTime *value) { *value = calendar; }
using BOOL = bool;
int networkInit = 0, networkCheck = 0, networkClients = 0;
bool connected = true;
int ACInitialize() { if (!networkInit) ++networkClients; return networkInit; }
int ACIsApplicationConnected(BOOL *result) { assert(networkClients == 1); *result = connected; return networkCheck; }
void ACFinalize() { --networkClients; }
bool NNResult_IsFailure(int status) { return status != 0; }
struct FSClient {};
struct FSCmdBlock {};
constexpr int FS_ERROR_FLAG_ALL = 1, FS_STATUS_OK = 0;
int clients = 0, added = 0, calls = 0, failAt = 0;
void *memalign(size_t alignment, size_t bytes) {
    void *p = nullptr;
    return posix_memalign(&p, alignment, bytes) == 0 ? p : nullptr;
}
void FSInit() {}
int FSAddClient(FSClient *, int) { if (!added) ++clients; return added; }
void FSDelClient(FSClient *, int) { --clients; }
void FSInitCmdBlock(FSCmdBlock *) {}
int FSGetFreeSpaceSize(FSClient *, FSCmdBlock *, char *path, uint64_t *size, int flags) {
    assert(clients == 1 && flags == FS_ERROR_FLAG_ALL);
    ++calls;
    if (calls == failAt) return -1;
    const std::string volume(path);
    if (volume == "/vol/storage_usb02") *size = 490ULL << 30;
    else if (volume == "/vol/storage_usb01") *size = 54ULL << 30;
    else if (volume == "/vol/external01") *size = 1;
    else { assert(volume == "/vol/storage_mlc01"); *size = 0; }
    return 0;
}

// The pinned WUT function reports neither confirmation nor cancellation.
unsigned syncRequests = 0;
void SYSSwitchToSyncControllerOnHBM() { ++syncRequests; }

struct GuiTrigger {
    enum { CHANNEL_1 = 1, BUTTON_A = 1, BUTTON_B = 2, BUTTON_X = 4, BUTTON_Y = 8,
           BUTTON_ZL = 16, BUTTON_ZR = 32, BUTTON_PLUS = 64, BUTTON_L = 128, BUTTON_R = 256, BUTTON_MINUS = 512 };
};
struct GuiController {
    int chan = 2, chanIdx = 1;
    struct Sample { uint32_t buttons_h = 0, buttons_d = 0; bool touched = false; } data, lastData;
};
struct CVideo {};
struct MainWindow {
    struct Grid {
        std::string filter;
        SearchUi::Order order = SearchUi::Order::Best;
        void setFilter(std::string f) { filter = f; }
        const std::string &filterText() const { return filter; }
        bool isSearching() const { return !filter.empty(); }
        void setResultOrder(SearchUi::Order value) { order = value; }
        SearchUi::Order resultOrder() const { return order; }
        size_t resultCount() const { return 7; }
        int resultPosition() const { return 1; }
        std::string searchNotice() const { return {}; }
        uint64_t getSelectedGame() const { return game; }
    } drc;
    Grid *activeGrid() { return &drc; }
    struct {
        UsbStatus status;
        UsbStatus usbStatus() const { return status; }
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
    struct {
        void draw(CVideo *, const std::string &, int, size_t, const std::string &, int, bool) {}
    } searchBar;
    int lastWpadChannel = -1, pendingKeyboardFrames = 0, inputCooldown = 0;
    bool badgeWiiRemote = false;
    std::function<void(const std::string &)> onFolderName;
    void search() { title = "Keyboard"; }
    void openQuickMenu(bool) { title = "Quick menu"; }
    void applySearch(const std::string &filter);
    void openUniversal() { title = "Console library"; }
    void openSearchTools(int32_t = 0);
    void openSearchOrder();
    void openSearchScope();
    void confirmPinnedSearch();
    bool handleSearchTap(int x, int y);
    void drawSearchBar(CVideo *);
    void openLibraryTools() { title = "Library"; }
    void openSettings() {}
    void openLauncherUpdates() {}
    void openUsbStatus(MenuActions::Action) {}
    void showNotice(std::string) { assert(false); }
    int resets = 0;
    void resetStartupFocus() { ++resets; }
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
    void openControllerCenter(MenuActions::Action back = {});
    void openController(int, MenuActions::Action);
    bool testControllerInput(const GuiController &);
};
#define _MAIN_WINDOW_H_
#include "menu/PlayerMenus.cpp"
#include "menu/SearchMenus.cpp"

static void controllerPairing() {
    MainWindow w;
    unsigned returns = 0;
    const auto back = [&] { ++returns; };
    auto &remote = Controllers::devices[2];
    w.openControllerCenter(back);
    assert(w.menu.label(0).find("Pair Wii Remote") == 0);
    assert(w.menu.label(1).find("Pair Bluetooth") == 0);
    const auto before = Controllers::refreshes;
    w.pick("Pair Wii Remote");
    assert(syncRequests == 1 && w.title == "Wii Remote or Wii U Pro");
    assert(w.menu.detail.find("SYNC") != std::string::npos && w.menu.label(w.focus) == "Refresh connected devices");
    assert(Controllers::refreshes == before && !returns && !w.launched);
    // A canceled system flow still returns through Controller Center.
    w.OnListMenuCancelled(w.listMenu);
    assert(w.title == "Controller Center" && Controllers::refreshes == before + 1 && !returns);
    w.pick("Pair Wii Remote");
    w.pick("Pairing tips");
    assert(w.title == "Wii Remote pairing" && w.menu.detail.find("red SYNC") != std::string::npos);
    remote.connected = remote.remote = true;
    remote.name = "Wii Remote";
    w.pick("Refresh connected devices");
    assert(w.title == "Controller Center" && Controllers::refreshes == before + 2);
    w.pick("P2  Wii Remote");
    w.OnListMenuCancelled(w.listMenu);
    assert(w.title == "Controller Center" && !returns);
    w.OnListMenuCancelled(w.listMenu);
    assert(returns == 1 && syncRequests == 2 && !w.launched);
    // A full wireless roster must keep both pairing actions on page one.
    for (auto &pad : Controllers::devices) pad.connected = true;
    w.openControllerCenter(back);
    assert(w.menu.label(0).find("Pair Wii Remote") == 0 && w.menu.label(1).find("Pair Bluetooth") == 0);
    w.pick("Pair Bluetooth");
    assert(syncRequests == 3 && w.menu.detail.find("Bloopair") != std::string::npos);
    w.pick("Pairing tips");
    assert(w.menu.hint.find("Koopair") != std::string::npos);
    w.OnListMenuCancelled(w.listMenu);
    assert(w.title == "Controller Center" && returns == 1);
    w.OnListMenuCancelled(w.listMenu);
    assert(returns == 2 && syncRequests == 3 && !w.launched);
    for (auto &pad : Controllers::devices) pad = {};
}

static void searchTools() {
    using namespace SearchUi;
    Focus focus{true};
    GamePicker::Layout matches;
    matches.replace({63});
    assert(focus.select(matches, 0, 0) == 63);
    matches.replace({300, 315, 63});
    assert(focus.select(matches, 63, 0) == 300);
    focus.followFirst = false;
    matches.replace({1, 300, 315, 63});
    assert(focus.select(matches, 315, 0) == 315);
    assert(GamePicker::Query("pokemon").sameAs(GamePicker::Query("Pokémon")));
    assert(label("  Pokémon \n") == "Pokémon" && label("  MK8  ") == "MK8");
    assert(label("one\ttwo") == "one two" && label("  ").empty());
    assert(hit(-525, Y) == Action::None && hit(-524, Y) == Action::Edit);
    assert(hit(93, Y) == Action::None && hit(210, Y + 34) == Action::None);
    assert(hit(428, Y - 35) == Action::None && hit(523, Y) == Action::Clear);
    assert(scoped("  @usb  super kart ", "@nes") == "@nes super kart ");
    assert(scoped("@USB", "") == "" && scoped("   ", "@usb") == "@usb");
    assert(display("@SNES") == "Super NES" && display("@usb game") == "USB games  ·  game");
    std::vector<uint64_t> ids{7, 2, 5, 1, 9};
    promote(ids, {1, 4, 5, 1});
    assert(ids == std::vector<uint64_t>({1, 5, 7, 2, 9}));
    MainWindow w;
    w.applySearch("@usb super kart");
    assert(!w.handleSearchTap(325, Y));
    assert(w.handleSearchTap(-200, Y) && w.title == "Keyboard");
    assert(w.handleSearchTap(224, Y));
    w.pick("Filter by");
    w.pick("Next");
    w.pick("Super NES");
    assert(w.drc.filter == "@snes super kart");
    w.openSearchTools();
    w.pick("Sort");
    w.pick("Favorites first");
    assert(w.drc.order == Order::Favorites);
    w.openSearchTools();
    w.pick("Pin search");
    assert(w.menu.label(w.focus) == "Cancel");
    w.pick("Cancel");
    assert(QuickSettings::get().pinnedSearch.empty());
    w.pick("Pin search");
    w.pick("Open at startup");
    assert(QuickSettings::get().pinnedSearch == w.drc.filter);
    w.pick("Unpin");
    w.pick("Remove pin");
    assert(QuickSettings::get().pinnedSearch.empty());
    w.pick("Edit search");
    assert(w.pendingKeyboardFrames && w.drc.filter == "@snes super kart");
    assert(w.handleSearchTap(428, Y));
    assert(w.drc.filter.empty() && w.inputCooldown && !w.launched);
}


static void systemSnapshot() {
    MainWindow w;
    Controllers::devices[0].battery = "Battery unknown";
    w.openSystemDashboard();
    assert(w.title == "System dashboard · 08:05");
    assert(w.menu.hint == "GamePad Battery unknown · Network connected");
    assert(!calls && !networkClients);
    w.pick("Storage and free space");
    assert(calls == 2 && !clients && w.menu.detail == "USB status unknown");
    assert(w.menu.hint.find("0.0 GiB") != std::string::npos && w.menu.hint.find("<0.1 GiB") != std::string::npos);
    connected = false;
    w.pick("System dashboard");
    assert(w.menu.hint.find("Network offline") != std::string::npos);
    w.gameList.status.volume = UsbStatus::Volume::Mount;
    std::strcpy(w.gameList.status.mountPath.data(), "/vol/storage_usb02");
    failAt = 4;
    w.pick("Storage and free space");
    assert(calls == 5 && !clients && w.menu.detail.find("490.0 GiB") != std::string::npos && w.menu.hint.find("SD unknown") != std::string::npos);
    networkCheck = -1;
    w.pick("System dashboard");
    assert(!networkClients && w.menu.hint.find("Network unknown") != std::string::npos);
    w.gameList.status.error = UsbStatus::Error::List;
    w.pick("Storage and free space");
    assert(calls == 7 && !clients && w.menu.detail == "USB scan failed");
    calendar = {24, 1};
    networkInit = -1;
    w.pick("System dashboard");
    assert(!networkClients && w.title.find("--:--") != std::string::npos);
    added = -1;
    w.pick("Storage and free space");
    assert(calls == 7 && !clients && w.menu.hint.find("Console unknown") != std::string::npos);
    calendar = {23, 59};
    assert(DashboardStatus::clock() == "23:59");
    assert(DashboardStatus::format((1ULL << 40) + (1ULL << 29)) == "1024.5 GiB");
    added = networkInit = networkCheck = 0;
    auto &status = w.gameList.status;
    status.error = UsbStatus::Error::None;
    status.mountPath = {};
    assert(!DashboardStatus::freeSpace(status).usb && calls == 9 && !clients);
    std::strcpy(status.mountPath.data(), "/vol/storage_usb01");
    assert(DashboardStatus::freeSpace(status).usb == (54ULL << 30) && calls == 12 && !clients);
    status.volume = UsbStatus::Volume::Device;
    assert(!DashboardStatus::freeSpace(status).usb && calls == 14 && !clients);
    status.volume = UsbStatus::Volume::Mount;
    status.mediaError = true;
    w.pick("System dashboard");
    w.pick("Storage and free space");
    assert(calls == 16 && !clients && w.menu.detail == "USB media error");
}

static void pluginStatus() {
    MainWindow w;
    auto back = [&] { w.OnListMenuCancelled(w.listMenu); };
    w.openSystemDashboard();
    assert(!FakeWups::acquired);
    w.pick("Aroma plugin files");
    assert(w.menu.detail == "Live status unavailable");
    w.pick("Files on SD");
    assert(w.menu.hint.find("Cannot read") != std::string::npos);
    back();

    const std::string dir = "fs:/vol/external01/wiiu/environments/aroma/plugins/";
    assert(FileIO::ensureDirectory(dir + "folder.wps/"));
    for (auto name : {"a.wps", "x.off", "z.wps", ".ignored.wps", "_disabled.wps"}) std::ofstream(dir + name) << "test";
    w.pick("Files on SD");
    assert(w.menu.size() == 3 && w.menu.label(1) == "a.wps" && w.menu.label(2) == "z.wps");
    w.pick("_disabled.wps");
    assert(w.menu.size() == 1 && w.menu.detail.find("Skipped") != std::string::npos);
    back();
    w.pick("z.wps");
    assert(w.menu.detail.find("unknown") != std::string::npos);
    back();
    assert(w.menu.label(w.focus) == "z.wps");
    back();
    w.pick("Manage in Aroma");
    assert(w.menu.detail.find("L + D-pad Down + Minus") != std::string::npos);
    assert(w.menu.hint.find("B + Down + Minus") != std::string::npos);
    w.pick("Aroma menu controls");
    assert(w.menu.detail.find("X to manage") != std::string::npos);
    back();
    back();
    assert(FakeWups::acquired == 1 && !w.launched);

    FakeWups::available = true;
    w.pick("Refresh status");
    assert(w.menu.detail == "7 loaded by Aroma" && w.menu.hint.find("queued for next") != std::string::npos);
    assert(!FakeWups::open && FakeWups::reads == 7);
    w.pick("Loaded plugins");
    assert(w.menu.label(0) == "Plugin 001   ·   v1.2");
    w.pick("Next");
    w.pick("Plugin 006");
    assert(w.menu.detail == "Álex  Smith" && w.menu.hint == "Example?");
    back();
    assert(w.menu.label(w.focus).find("006") != std::string::npos);
    back();
    assert(FakeWups::reads == 7);
    FakeWups::level = 2;
    FakeWups::total = 0;
    FakeWups::queued = false;
    w.pick("Refresh status");
    assert(w.menu.detail == "0 loaded by Aroma" && w.menu.hint == "No plugin reload queued");
    FakeWups::total = 200;
    FakeWups::format = 4;
    w.pick("Refresh status");
    w.pick("Loaded plugins");
    assert(w.menu.hint == "Plugin metadata unavailable" && FakeWups::reads == 7);
    back();
    FakeWups::format = 2;
    const auto status = AromaPlugins::status();
    assert(status.loaded == 200 && status.entries.size() == 126 && FakeWups::reads == 135);
    assert(status.entries.front().name == std::string(256, 'B'));
    FakeWups::level = 4;
    assert(!AromaPlugins::status().loaded);
    FakeWups::level = 3;
    FakeWups::missing = "WUPSGetMetaInformation";
    assert(AromaPlugins::status().entries.empty());
    FakeWups::missing = "WUPSWillReloadPluginsOnNextLaunch";
    FakeWups::total = 1;
    assert(!AromaPlugins::status().reload);
    assert(!FakeWups::open && !w.launched);
    const auto calls = FakeWups::acquired;
    PluginMenu safe([&](const std::string &name, MenuActions menu, int32_t row) {
        w.openListMenu(name, std::move(menu), row);
    }, [] {}, true);
    safe.open();
    assert(w.menu.detail.find("Recovery mode") != std::string::npos && FakeWups::acquired == calls);
    for (int i = 0; i < 129; ++i) std::ofstream(dir + std::to_string(i) + ".wps") << i;
    const auto files = AromaPlugins::files();
    assert(files.truncated && files.names.size() == 128);
    std::string original;
    std::ifstream(dir + "a.wps") >> original;
    assert(original == "test");
}

int main() {
    systemSnapshot();
    pluginStatus();
    searchTools();
    controllerPairing();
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
        assert(w.drc.filter == "@snes");
    }
    w.openDashboardSettings();
    w.pick("Use my own library");
    w.pick(w.menu.label(w.focus));
    assert(!QuickSettings::personal() && !w.resets);
    w.pick("Use my own library");
    w.pick("Use personal settings");
    assert(QuickSettings::personal() && w.resets == 1);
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

    w.openSystemDashboard();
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
    const auto requests = syncRequests;
    w.pick("Pair Bluetooth");
    assert(syncRequests == requests + 1);
    w.pick("Refresh connected devices");
    assert(w.title == "Controller Center");
    w.OnListMenuCancelled(w.listMenu);
    assert(w.title.find("System dashboard") == 0);
    std::cout << "PASS player dialogs, profiles, filters, activity, inventory and controller transitions\n";
}
