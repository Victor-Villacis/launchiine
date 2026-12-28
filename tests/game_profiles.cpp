// All relative test files live in run.sh's temporary dialog directory.
#include "fs/FileIO.h"
#include "game/GameProfiles.h"
#include "menu/MenuActions.h"
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <utility>

namespace Wishlist {
    std::string active = "shared";
    std::string profilePath() { return active.empty() ? "" : active + "/wishlist.txt"; }
} // namespace Wishlist

namespace FSUtils {
    bool failWrites = false;
    bool CreateSubfolder(const char *dir) { return FileIO::ensureDirectory(dir); }
    int LoadFileToMem(const char *path, uint8_t **data, uint32_t *size, uint32_t limit) {
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            errno = ENOENT;
            return -1;
        }
        std::string bytes(std::istreambuf_iterator<char>(file), {});
        if (bytes.empty() || bytes.size() > limit) return -2;
        *size = bytes.size();
        *data = static_cast<uint8_t *>(std::malloc(*size));
        std::memcpy(*data, bytes.data(), *size);
        return *size;
    }
    int saveBufferToFile(const char *path, const void *data, uint32_t size) {
        if (failWrites) return -1;
        return FileIO::save(path, data, size);
    }
} // namespace FSUtils
#include "game/GameProfiles.cpp"
namespace Controllers {
    Device pad, empty;
    const Device &get(int channel) { return channel == 1 ? pad : empty; }
    void refresh() {}
} // namespace Controllers
struct MainWindow {
    GameProfiles::Store gameProfiles;
    MenuActions menu;
    MenuActions::Action center;
    std::string title;
    void chooseControllerProfile(std::string, const std::string &, MenuActions::Action);
    void checkControllerProfile(const std::string &, MenuActions::Action, MenuActions::Action);
    void showNotice(const std::string &) {}
    void openListMenu(std::string name, MenuActions m) {
        title = name;
        menu  = std::move(m);
    }
    void openControllerCenter(MenuActions::Action back) { center = back; }
    void pick(const std::string &prefix) {
        for (size_t i = 0; i < menu.size(); ++i)
            if (menu.label(i).find(prefix) == 0) {
                auto action = menu.take(i);
                menu        = {};
                action();
                return;
            }
        assert(false);
    }
};
#define _MAIN_WINDOW_H_
#include "menu/ControllerProfiles.cpp"

int main() {
    const std::string t = "T:0005000011110000", r = "R:0005000011110000", a = "A:0005000011110000";
    MainWindow w;
    auto &profiles = w.gameProfiles;
    assert(profiles.select() && profiles.get(t).empty());
    assert(!profiles.set("T:foo", "value") && !profiles.set("P:nes", "bad\tname"));
    assert(profiles.set("P:nes", "RetroArch") && profiles.set(a, "FCE Ultra GX"));
    GameProfiles::Store old;
    assert(old.select());
    assert(profiles.set(r, "Example|A|B") && profiles.get(t).empty());
    assert(!old.set(t, "Stale") && old.select() && old.get(r) == "Example|A|B");
    Controllers::pad.connected = true;
    Controllers::pad.name      = "DualSense";
    unsigned starts = 0, backs = 0;
    auto start = [&] { ++starts; };
    auto back  = [&] { ++backs; };
    w.chooseControllerProfile(t, "Example", back);
    Controllers::pad.connected = false;
    w.pick("P2  DualSense");
    assert(w.menu.size() == 1 && profiles.get(t).empty());
    Controllers::pad.connected = true;
    w.chooseControllerProfile(t, "Example", back);
    w.pick("P2  DualSense");
    assert(backs == 1 && GameProfiles::model(profiles.get(t)) == "DualSense");
    w.checkControllerProfile(t, start, back);
    assert(starts == 1);
    Controllers::pad.battery = "Low";
    w.checkControllerProfile(t, start, back);
    assert(starts == 2);
    Controllers::pad.source = "Model defaults";
    w.checkControllerProfile(t, start, back);
    assert(w.menu.hint.find("changed") != std::string::npos && starts == 2);
    Controllers::pad.source    = "Wii U labels";
    Controllers::pad.labels[0] = "Cross";
    w.checkControllerProfile(t, start, back);
    assert(w.title == "Controller check" && starts == 2 && w.menu.hint.find("changed") != std::string::npos);
    w.pick("Cancel");
    assert(backs == 2 && starts == 2);
    Controllers::pad.connected = false;
    w.checkControllerProfile(t, start, back);
    w.pick("Continue once");
    assert(starts == 3 && !profiles.get(t).empty());
    w.checkControllerProfile(t, start, back);
    w.pick("Controller Center");
    Controllers::pad.connected = true;
    Controllers::pad.labels    = Controllers::NINTENDO;
    w.center();
    assert(starts == 3 && w.menu.label(0) == "Cancel");
    w.pick("Check again");
    assert(starts == 4);
    FSUtils::failWrites = true;
    assert(!profiles.set(t, "") && !profiles.get(t).empty());
    FSUtils::failWrites = false;
    Wishlist::active    = "personal";
    assert(!profiles.set(t, "") && profiles.select() && profiles.get(t).empty());
    assert(profiles.set(t, "Separate"));
    Wishlist::active = "shared";
    assert(profiles.select() && GameProfiles::model(profiles.get(t)) == "DualSense");
    w.chooseControllerProfile(t, "Example", back);
    w.pick("Any controller");
    assert(profiles.get(t).empty());
    const char *file = "shared/game-profiles.tsv", *previous = "shared/game-profiles.tsv.prev";
    assert(rename(file, previous) == 0);
    GameProfiles::Store restore;
    assert(restore.select() && restore.get(a) == "FCE Ultra GX");
    assert(restore.set(a, "") && restore.get("P:nes") == "RetroArch");
    std::ofstream(file, std::ios::app) << "tamper";
    GameProfiles::Store broken;
    assert(!broken.select() && !broken.set(t, "Lost"));
    assert(!restore.set(a, "Replacement") && !restore.select());
    Wishlist::active.clear();
    assert(!profiles.select() && !profiles.set(t, "No profile"));
    std::cout << "Controller preferences PASS for model, layout, fallback, per-user isolation and failed writes\n";
}
