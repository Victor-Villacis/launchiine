// Exercise production menu callbacks against a disposable SD-shaped tree.
// All dispatches below are observed by a fake main window.
#include "game/EmulatorLibrary.cpp"
#include "game/GameDb.h"
#include "menu/EmulatorBrowser.h"
#include "menu/LibraryBrowser.h"
#include "menu/MenuActions.h"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#define DEBUG_FUNCTION_LINE(...) ((void) 0)
#define _MAIN_WINDOW_H_
using Action = MenuActions::Action;

namespace GameDb {
    bool get(const std::string &, Info &) { return false; }
    std::shared_ptr<const Cover> peekCover(const std::string &) { return {}; }
    std::shared_ptr<Cover> localPoster(const std::string &) { return {}; }
} // namespace GameDb
namespace FSUtils {
    std::string fixture;
    int LoadFileToMem(const char *, uint8_t **out, uint32_t *n, size_t limit) {
        if (fixture.empty()) return -1;
        assert(fixture.size() <= limit);
        *n   = fixture.size();
        *out = static_cast<uint8_t *>(std::malloc(*n));
        std::memcpy(*out, fixture.data(), *n);
        return *n;
    }
} // namespace FSUtils
namespace TitleLauncher {
    enum class Route { Homebrew,
                       Missing };
    struct Plan {
        uint64_t id;
        Route route;
    };
    Plan inspect(uint64_t id, bool valid) { return {id, valid ? Route::Homebrew : Route::Missing}; }
} // namespace TitleLauncher
struct Item {
    uint64_t titleId;
    std::string name, productCode, longName;
    uint32_t appType = 0;
    bool mcpInfo     = true;
};
const char *storageLabel(const Item &) { return "USB"; }
struct MainWindow {
    std::unique_ptr<LibraryBrowser> browser;
    std::unique_ptr<EmulatorBrowser> emulators;
    MenuActions menu;
    std::string title, notice, libraryPrefill, lastKey;
    int pendingKeyboardFrames = 0;
    Action onFolderName, pending;
    std::function<void(bool, const std::string &)> libraryKeyboard;
    uint64_t requested = 0, installed = 0;
    bool reject = false;
    struct {
        std::vector<Item *> rows;
        const auto &snapshot() { return rows; }
        size_t readyTitleCount() { return rows.size(); }
        Item *getGameInfo(uint64_t id) {
            for (auto *p : rows)
                if (p->titleId == id) return p;
            return nullptr;
        }
    } gameList;
    struct {
        std::string keyFor(uint64_t) { return {}; }
    } catalog;
    struct {
        std::map<std::string, std::string> data;
        void select() {}
        std::string get(const std::string &k) { return data[k]; }
        bool set(const std::string &k, const std::string &v) {
            data[k] = v;
            return true;
        }
    } gameProfiles;
    struct List {
        void setCover(uint16_t, uint16_t, const uint16_t *) {}
    } list, *listMenu = &list;
    void openEmulators(bool);
    void openLibraryTools() {}
    void openListMenu(std::string t, MenuActions m, int = 0) {
        title = t;
        menu  = std::move(m);
    }
    void showNotice(std::string t) { notice = t; }
    void chooseControllerProfile(std::string key, std::string, Action) { lastKey = key; }
    void checkControllerProfile(std::string key, Action start, Action) {
        lastKey = key;
        pending = start;
    }
    void OnGameLaunchSplashScreen(void *, uint64_t id) { installed = id; }
    void dispatch(TitleLauncher::Plan plan, std::optional<int>, Action fail) {
        if (reject) return fail();
        requested = plan.id;
    }
    void pick(std::string prefix) {
        for (size_t i = 0; i < menu.size(); ++i)
            if (!menu.label(i).find(prefix)) {
                auto action = menu.take(i);
                menu        = {};
                action();
                return;
            }
        std::cerr << "Missing " << prefix << " in " << title << "\n";
        assert(false);
    }
    void back() {
        auto action = std::move(menu.back);
        assert(action);
        menu = {};
        action();
    }
    void focus(size_t i) {
        assert(menu.shelf && i < menu.shelf->total);
        auto show = menu.shelf->reopen;
        menu = {};
        show(i);
    }
};
void LibraryBrowser::stop() {}
void LibraryBrowser::scopes() {}
void LibraryBrowser::run(const std::string &, Action job, Action done, bool) {
    job();
    done();
}
void LibraryBrowser::location(const std::string &path, Action back, size_t) { message(path, std::move(back)); }
void LibraryBrowser::message(const std::string &label, Action back) {
    MenuActions m;
    m.add("Return", back);
    window.openListMenu(label, std::move(m));
}
#include "menu/EmulatorBrowser.cpp"

static void testShelves() {
    MainWindow w;
    Item vc{0x0005000011223344ULL, "Console", "WUP-N-FABC", "Console"};
    w.gameList.rows = {&vc};
    // Same key as the installed NES title. The file must remain a separate
    // cartridge, even when a previous search left the live snapshot bound.
    const std::string body =
            "0005000011223344\tnes\tFile.nes\tExample\tSample\tPuzzle\t1993\t2\tFamily\tFCE Ultra GX\t7\n"
            "0000000000000002\tnds\tTest.nds\tDS test\t\t\t\t\t\t\t7\n"
            "0000000000000003\tn64\tTest.z64\t64 test\t\t\t\t\t\t\t7\n"
            "0000000000000004\tarcade\tTest.zip\tArcade test\t\t\t\t\t\t\t7\n";
    char header[48];
    std::snprintf(header, sizeof(header), "LUE1\t4\t%08X\n", unsigned(crc32(0, reinterpret_cast<const Bytef *>(body.data()), body.size())));
    FSUtils::fixture = header + body;
    const std::string root = "fs:/vol/external01/fceugx/roms/";
    std::filesystem::create_directories(root);
    std::ofstream(root + "alpha.nes") << "fixture";
    for (int i = 0; i < 8; ++i) std::ofstream(root + "Z" + std::to_string(i) + ".nes") << "fixture";
    w.openEmulators(false);
    assert(w.menu.detail == "13 SD files · 1 Virtual Console");
    bool returned = false;
    w.emulators->open(false, [&] { returned = true; });
    assert(w.title == "Library   /   SD emulators" && w.menu.shelf && w.menu.shelf->total == 9);
    assert(w.menu.label(0) == "NES" && w.menu.shelf->tiles[0].note == "10 files");
    assert(w.menu.shelf->tiles[1].note == "Folder setup");
    assert(w.menu.shelf->tiles[0].description=="FCE Ultra GX · sd:/fceugx/roms/");
    for (size_t i = 0; i < w.menu.size(); ++i) {
        const auto &tile = w.menu.shelf->tiles[i];
        assert(tile.label == w.menu.label(i) && tile.kind == Shelf::Kind::Folder && !tile.liveId);
    }
    w.pick("Super NES");
    assert(!w.menu.shelf && w.menu.detail == "sd:/snes9xgx/roms/");
    w.pick("Homebrew Loader help");
    w.back();
    w.pick("Other systems");
    assert(w.menu.shelf->focus == 1);
    w.pick("Game Boy Advance");
    w.back();
    assert(w.menu.shelf->focus == 4);

    w.pick("NES");
    assert(w.title == "SD emulators   /   NES" && w.menu.shelf->total == 10 && w.menu.size() == ShelfLayout::PAGE);
    assert(w.menu.label(0) == "alpha" && w.menu.label(1) == "Example");
    for (size_t i = 0; i < w.menu.size(); ++i) {
        const auto &tile = w.menu.shelf->tiles[i];
        assert(tile.kind == Shelf::Kind::Cartridge && !tile.liveId && tile.label == w.menu.label(i));
    }
    w.pick("Example");
    assert(!w.menu.shelf && w.menu.hint.find("FCE Ultra GX") != std::string::npos);
    assert(w.menu.label(0) == "Game information");
    w.pick("Location");
    assert(w.title == "sd:/roms/nes/File.nes");
    w.pick("Return");
    w.back();
    assert(w.menu.shelf->focus == 1);
    w.focus(9);
    w.pick("Z7");
    w.pick("Game information");
    assert(w.menu.hint == "File size matches inventory");
    w.pick("Location");
    assert(w.title == "sd:/fceugx/roms/Z7.nes");
    w.pick("Return");
    w.back();
    assert(w.menu.shelf->focus == 9 && w.menu.label(w.menu.shelf->local()) == "Z7");
    w.back();
    assert(w.menu.shelf->focus == 0);
    w.focus(8);
    w.pick("Nintendo DS");
    assert(w.menu.shelf->total == 1 && w.menu.label(0) == "DS test");
    w.pick("DS test");
    w.back();
    w.back();
    assert(w.menu.shelf->focus == 8);
    w.back();
    assert(returned && !w.installed && !w.requested && !w.pending);

    // Picking the advanced library again must restore its own Back path.
    w.openEmulators(false);
    w.pick("Emulators & folders");
    w.pick("NES");
    w.back();
    assert(!w.menu.shelf && w.title == "Emulators & folders");
    std::cout << "Emulator shelves PASS for live title exclusion, file sorting, setup, paths and focus across pages\n";
}

int main() {
    MainWindow w;
    Item vc{0x0005000011223344ULL, "Console", "WUP-N-JABC", "Console"};
    Item a{0x0005000F00000002ULL, "FCE Ultra GX"}, b{0x0005000F00000003ULL, "RetroArch"};
    w.gameList.rows = {&vc, &a, &b};
    w.openEmulators(false);
    w.pick("Browse games");
    w.pick("Console");
    w.pick("Start installed game");
    assert(w.installed == vc.titleId && !w.requested);
    w.gameList.rows = {&a, &b};
    w.openEmulators(false);
    assert(w.title == "Emulator library");
    w.pick("Emulators & folders");
    assert(w.menu.size() == 6);
    w.pick("NES");
    assert(w.menu.detail == "sd:/fceugx/roms/");
    w.pick("Open FCE Ultra GX");
    w.pick("Cancel");
    assert(!w.requested && !w.pending);
    w.pick("Open FCE Ultra GX");
    w.gameList.rows = {};
    w.pick("Open FCE Ultra GX");
    assert(!w.requested && w.title.find("unavailable") != std::string::npos);
    w.pick("Return");
    assert(w.menu.hint.find("L + R") != std::string::npos && w.menu.hint.find("FCE Ultra GX") != std::string::npos);
    w.pick("Homebrew Loader help");
    assert(w.menu.detail.find("D-pad Down") != std::string::npos);
    w.pick("Back to folder");
    w.pick("Other systems");
    w.pick("Game Boy Advance");
    assert(w.menu.detail == "sd:/vbagx/roms/");
    w.pick("Other systems");
    w.pick("Genesis");
    assert(w.menu.detail == "sd:/wiiu/apps/genplusultimate/roms/");
    Item genesis{0x0005000F00000004ULL, "GenPlusGX"};
    w.gameList.rows = {&genesis};
    w.pick("Other systems");
    w.pick("Genesis");
    w.pick("Open GenPlusGX");
    w.pick("Open GenPlusGX");
    assert(w.requested == genesis.titleId && w.installed == vc.titleId);
    w.requested = 0;
    w.gameList.rows = {&vc, &a};
    std::filesystem::create_directories("fs:/vol/external01/fceugx/roms");
    const auto native = "fs:/vol/external01/fceugx/roms/Native.nes";
    std::ofstream(native) << "fixture";
    w.openEmulators(false);
    assert(w.menu.detail == "1 SD file · 1 Virtual Console");
    w.pick("SD backups");
    assert(w.menu.size() == 2 && w.menu.label(1).find("Native") == 0);
    w.pick("Native");
    w.pick("Open FCE Ultra GX");
    w.pick("Open FCE Ultra GX");
    assert(w.pending);
    std::filesystem::remove(native);
    w.pending();
    w.pending = {};
    assert(!w.requested);
    w.gameList.rows = {&a, &b};
    w.openEmulators(false);
    assert(w.menu.detail == "0 SD files · 0 Virtual Console");
    w.pick("Emulators & folders");
    w.pick("NES");
    w.pick("Open RetroArch");
    assert(w.menu.hint.find("freeze") != std::string::npos);
    w.pick("Cancel");
    const std::string body = "000000001234ABCD\tnes\tFile.nes\tExample\tSample\tPuzzle\t1993\t2\tFamily\tFCE Ultra GX\t7\n";
    char header[48];
    std::snprintf(header, sizeof(header), "LUE1\t1\t%08X\n", unsigned(crc32(0, reinterpret_cast<const Bytef *>(body.data()), body.size())));
    FSUtils::fixture = header + body;
    std::filesystem::create_directories("fs:/vol/external01/roms/nes");
    const char *file = "fs:/vol/external01/roms/nes/File.nes";
    std::ofstream(file) << "fixture";
    w.gameProfiles.data["A:000000001234ABCD"] = "Unavailable";
    w.openEmulators(false);
    w.pick("Platform");
    w.pick("NES");
    w.pick("Preferred emulator");
    w.pick("RetroArch");
    assert(w.gameProfiles.data["P:nes"] == "RetroArch");
    w.pick("Browse games");
    w.pick("Example");
    assert(w.menu.label(0).find("Open RetroArch") == 0);
    w.pick("Open RetroArch");
    assert(w.menu.label(0) == "Cancel");
    w.pick("Cancel");
    assert(!w.pending && !w.requested);
    auto confirm = [&] {
        w.pick("Open RetroArch");
        w.pick("Open RetroArch");
        assert(w.lastKey == "R:000000001234ABCD" && w.pending);
    };
    confirm();
    std::ofstream(file) << "x";
    w.pending();
    assert(!w.requested);
    w.pick("Return");
    std::ofstream(file) << "fixture";
    confirm();
    b.name = "Different";
    w.pending();
    assert(!w.requested);
    b.name = "RetroArch";
    w.pick("Return");
    confirm();
    b.mcpInfo = false;
    w.pending();
    assert(!w.requested);
    b.mcpInfo = true;
    w.pick("Return");
    confirm();
    w.reject = true;
    w.pending();
    assert(!w.requested);
    w.reject = false;
    w.pick("Return");
    assert(w.title == "Example");
    w.pick("Preferred emulator");
    w.pick("FCE Ultra GX");
    assert(w.menu.label(0).find("Open FCE Ultra GX") == 0);
    confirm();
    w.pending();
    assert(w.requested == b.titleId && w.installed == vc.titleId);
    std::cout << "Emulator menu PASS for live VC, app preference order, cancel, changed files, stale apps, failed dispatch and confirmed handoff\n";
    testShelves();
}
