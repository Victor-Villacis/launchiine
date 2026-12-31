#include "game/SearchTags.h"
#include "gui/GamePicker.h"
#include "system/BootTrace.h"
#include "system/UsbTrace.h"
#include "system/LauncherUpdate.h"
#include "system/StartupHealth.h"
#include "menu/MenuActions.h"
#include "../src/common/common.h"
#include <cassert>
#include <fstream>
#include <iostream>

struct SampleTitle {
    uint64_t titleId;
    uint32_t appType;
    std::string productCode;
    const char *location;
};
static const char *storageLabel(const SampleTitle &game) { return game.location; }

static void put(const std::string &path, const std::string &text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    assert(file);
}
static std::string get(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    assert(file);
    return {std::istreambuf_iterator<char>(file), {}};
}

static void usbTrace(const std::string &root) {
    assert(FileIO::ensureDirectory(root));
    put(root + "/diagnostics.txt", "launchiine diagnostics v1\n");
    BootTrace::Trace trace(root);
    trace.begin();
    UsbTrace recorder;
    UsbStatus status;
    recorder.observe(status, trace);
    const auto scan = [&](size_t count, UsbStatus::Error error = UsbStatus::Error::None) {
        ++status.scans;
        status.latestGames = count;
        status.error = error;
        recorder.observe(status, trace);
        recorder.observe(status, trace);
    };
    scan(0);
    scan(174);
    scan(174);
    scan(164);
    scan(164, UsbStatus::Error::List);
    scan(164, UsbStatus::Error::Open);
    scan(164);
    scan(0);
    scan(0);
    scan(174);
    status.mediaError = true;
    recorder.observe(status, trace);
    recorder.observe(status, trace);
    assert(status.summary() == "USB media error");
    assert(status.scanDetails() == "Power off before checking USB");
    assert(get(root + "/boot-trace.txt") == "launchiine trace v1\nboot\nusb-no-games\nusb-games-listed\nusb-count-dropped\n"
                                            "title-scan-failed\nusb-games-listed\nusb-no-games\nusb-games-listed\nusb-media-error\n");
}

static void trace(const std::string &root) {
    BootTrace::Trace current(root);
    const auto marker = root + "/diagnostics.txt", log = root + "/boot-trace.txt";
    const std::string token = "launchiine diagnostics v1\n";
    const std::string header = "launchiine trace v1\nboot\n";
    current.begin();
    current.mark("ready");
    assert(access(root.c_str(), F_OK) != 0);
    assert(FileIO::ensureDirectory(root));
    for (const auto &invalid : {std::string(), token.substr(0, token.size() - 1), token + "\n", token + '\0', token + "trailing"}) {
        put(marker, invalid);
        current.begin();
        current.mark("ready");
        assert(access(log.c_str(), F_OK) != 0 && get(marker) == invalid);
    }
    put(marker, token);
    current.begin();
    current.mark("library-ready");
    current.mark("bad\nphase");
    current.mark("bad\0phase");
    current.mark("-bad");
    current.mark("bad-");
    current.mark("bad--phase");
    current.mark("boot");
    current.mark("Account");
    current.mark("this-very-long-label-will-exceed-the-allowed-limit");
    assert(get(log) == header + "library-ready\n");
    current.begin();
    current.mark("switch");
    const auto previous = header + "library-ready\nboot\nswitch\n";
    assert(get(log) == previous);
    put(marker, "disabled");
    current.begin();
    current.mark("ready");
    assert(get(log) == previous);
    put(marker, token);
    put(log, previous + "prof");
    current.begin();
    current.mark("recovery");
    assert(get(log) == previous + "prof [incomplete]\nboot\nrecovery\n");
    put(log, "foreign file replacement");
    current.mark("ready");
    assert(get(log) == "foreign file replacement");
    for (const auto &foreign : {std::string(), std::string("foreign"), header.substr(0, header.size() - 1)}) {
        put(log, foreign);
        current.begin();
        current.mark("ready");
        assert(get(log) == foreign);
    }
    const std::string nearLimit = header + std::string(8192 - header.size() - 6, 'a') + "\n";
    put(log, nearLimit);
    current.begin();
    current.mark("ready");
    current.begin();
    assert(get(log) == nearLimit + "boot\n" && get(log).size() == 8192);
    put(log, nearLimit + "x");
    current.begin();
    assert(get(log) == nearLimit + "x");
    std::cout << "PASS opt-in startup trace, interrupted writes, foreign files and size limit\n";
}

static void boot(const std::string &root) {
    using StartupHealth::Monitor;
    using StartupHealth::Result;
    Monitor lost(root);
    lost.begin();
    assert(lost.healthy([](const char *) { errno = EROFS; return -1; }) == Result::CleanupFailed);
    assert(!lost.pending() && lost.healthy() == Result::Waiting);
    assert(lost.observe(300, true, true) == Result::Waiting);
    assert(get(root + "/startup-1.pending") == "launchiine startup v1\n");
    assert(std::remove((root + "/startup-1.pending").c_str()) == 0);

    // Leave a marker that appeared after begin() to its own writer.
    Monitor own(root);
    own.begin();
    own.begin(); // Re-entry must not count as a second failed startup.
    assert(access((root + "/startup-2.pending").c_str(), F_OK) != 0);
    put(root + "/startup-2.pending", "launchiine startup v1\n");
    assert(own.healthy() == Result::Cleared);
    own.begin();
    assert(!own.pending());
    assert(get(root + "/startup-2.pending") == "launchiine startup v1\n");
    assert(std::remove((root + "/startup-2.pending").c_str()) == 0);
    Monitor a(root), b(root), c(root), d(root);
    a.begin();
    assert(!a.recovering() && a.pending());
    b.begin();
    assert(!b.recovering());
    c.begin();
    assert(c.recovering() && !c.manual());
    assert(c.observe(1200, false, true) == Result::Waiting);  // picker
    assert(c.observe(1230, true, false) == Result::Waiting);  // scan incomplete
    assert(c.observe(1260, true, true) == Result::Waiting);   // empty library is valid
    assert(c.observe(1379, true, true) == Result::Waiting);   // grace since first usable frame
    assert(c.observe(1380, false, true) == Result::Waiting);  // a dialog is open again
    assert(c.pending() && c.observe(1410, true, true) == Result::Cleared);
    assert(c.recovering() && !c.pending());
    assert(c.observe(1440, true, true) == Result::Waiting);
    const auto marker = root + "/safe-mode.txt";
    constexpr const char *safe = "launchiine safe v1\n";
    put(marker, safe);
    for (unsigned i = 0; i < 3; ++i) {
        Monitor requested(root);
        requested.begin();
        assert(requested.recovering() && requested.manual() && !requested.pending());
        requested.healthy();
        assert(get(marker) == safe);
        assert(access((root + "/startup-1.pending").c_str(), F_OK) != 0);
    }
    // A deliberate maintenance boot must not consume an unfinished
    // startup or a foreign marker. Removing the request resumes tracking.
    put(root + "/startup-1.pending", "launchiine startup v1\n");
    Monitor maintenance(root);
    maintenance.begin();
    maintenance.healthy();
    assert(maintenance.manual() && get(root + "/startup-1.pending") == "launchiine startup v1\n");
    assert(access((root + "/startup-2.pending").c_str(), F_OK) != 0);
    put(marker, std::string(safe) + "trailing");
    d.begin();
    assert(!d.recovering() && !d.manual() && d.pending());
    assert(get(marker) == std::string(safe) + "trailing");
    // The Wii U supports append mode but not exclusive-create flags.
    // Existing empty files, directories and foreign tokens must survive.
    const auto empty = root + "/empty";
    put(empty, "");
    assert(StartupFile::create(empty.c_str()) < 0 && get(empty).empty());
    assert(StartupFile::create(root.c_str()) < 0);
    put(root + "/startup-1.pending", "foreign");
    assert(d.healthy() == Result::CleanupFailed && !d.pending());
    Monitor e(root);
    e.begin();
    assert(!e.recovering() && get(root + "/startup-1.pending") == "foreign");
}

static std::string executable(bool plugin, char fill) {
    std::string bytes(2051, fill);
    bytes.replace(0, 9, "\x7f" "ELF\x01\x02\x01\xca\xfe", 9);
    bytes.replace(9, 2, plugin ? "PL" : "\0\0", 2);
    bytes.replace(16, 4, "\xfe\x01\x00\x14", 4);
    return bytes;
}
static std::string record(const std::string &bytes) {
    char crc[32];
    std::snprintf(crc, sizeof(crc), "%zu %08lx\n", bytes.size(), (unsigned long)crc32(0, (const Bytef *)bytes.data(), bytes.size()));
    return crc;
}

static void update(const std::string &root) {
    using namespace LauncherUpdate;
    Installation app{root};
    const auto aroma = root + "/environments/aroma/";
    const auto menu = aroma + "men.rpx", plugin = aroma + "plugins/launchiine_helper.wps";
    const auto stage = app.directory();
    assert(FileIO::ensureDirectory(aroma + "plugins") && FileIO::ensureDirectory(stage));
    auto fresh = executable(false, 'm'), helper = executable(true, 'p');
    auto previous = executable(false, 'o'), prevHelper = executable(true, 'h');
    auto manifest = "launchiine-v1\nv1.2.3\n" + record(fresh) + record(helper);
    Package approved;
    for (const auto &text : {manifest + "x", manifest.substr(0, manifest.size() - 1),
            "launchiine-v1\nv1.2.03\n" + record(fresh) + record(helper),
            "launchiine-v1\nv1.2.3\n999999999 12345678\n" + record(helper)}) assert(!parse(text, approved));
    put(menu, previous);
    put(plugin, prevHelper);
    put(stage + "men.rpx", fresh);
    put(stage + "launchiine_helper.wps", helper);
    put(stage + "manifest.txt", manifest);
    assert(app.read(approved) && approved.version == "v1.2.3");
    put(stage + "manifest.txt", "broken");
    assert(app.install(approved, std::rename) == Result::Changed);
    put(stage + "manifest.txt", manifest);
    put(stage + "men.rpx", previous);
    assert(app.install(approved, std::rename) == Result::Invalid);
    put(stage + "men.rpx", fresh);
    put(menu + ".launchiine-off", "existing");
    assert(app.install(approved, std::rename) == Result::Blocked);
    assert(!std::remove((menu + ".launchiine-off").c_str()));
    for (int fail = 1; fail <= 5; ++fail) {
        int n = 0;
        auto move = [&](const char *from, const char *to) {
            ++n;
            if (n == fail && fail != 5) return -1;
            if (n == 2 && fail == 5) put(stage + "men.rpx", previous);
            return std::rename(from, to);
        };
        assert(app.install(approved, move) == Result::Restored);
        assert(get(menu) == previous && get(plugin) == prevHelper);
        put(stage + "men.rpx", fresh);
    }
    // Fail both menu activation and the first reversal. Neither previous
    // file may be lost, even though the caller must now restore them by hand.
    int moves = 0;
    auto interrupted = [&](const char *from, const char *to) {
        return ++moves >= 4 ? -1 : std::rename(from, to);
    };
    assert(app.install(approved, interrupted) == Result::Interrupted);
    assert(get(stage + "previous.rpx") == previous && get(stage + "previous.wps") == prevHelper);
    assert(app.install(approved, std::rename) == Result::Blocked);
    assert(!std::rename(plugin.c_str(), (stage + "launchiine_helper.wps").c_str()));
    assert(!std::rename((stage + "previous.wps").c_str(), plugin.c_str()));
    assert(!std::rename((stage + "previous.rpx").c_str(), menu.c_str()));
    assert(app.install(approved, std::rename) == Result::Applied);
    assert(get(menu) == fresh && get(plugin) == helper);
    assert(get(stage + "previous.rpx") == previous && get(stage + "previous.wps") == prevHelper);
    assert(app.install(approved, std::rename) == Result::Blocked);
}

// Exercise the same dialog callbacks that run on Wii U. The runner changes
// directory into a new temporary host tree before constructing any "fs:" paths.
struct MainWindow {
    MenuActions menu;
    int32_t selected = -1;
    void openSystemDashboard() {}
    void openLauncherUpdates();
    void openListMenu(const std::string &, MenuActions items, int32_t focus = 0) {
        menu = std::move(items);
        selected = focus;
    }
    void choose(int index) {
        auto action = menu.take(index);
        assert(action);
        menu = {};
        action();
    }
};
#define _MAIN_WINDOW_H_
#include "menu/LauncherUpdate.cpp"

static void pairedUpdateDialog() {
    using namespace LauncherUpdate;
    const Installation app;
    const auto stage = app.directory();
    const auto aroma = app.root + "/environments/aroma/";
    const auto menu = aroma + "men.rpx", plugin = aroma + "plugins/launchiine_helper.wps";
    const auto fresh = get(stage + "men.rpx"), helper = get(stage + "launchiine_helper.wps");
    const auto manifest = get(stage + "manifest.txt");
    const auto previous = executable(false, 'o'), prevHelper = executable(true, 'h');
    assert(FileIO::ensureDirectory(aroma + "plugins"));
    put(menu, previous);
    put(plugin, prevHelper);
    MainWindow window;
    for (auto name : {"previous.wps", "previous.rpx"}) {
        put(stage + name, "keep");
        window.openLauncherUpdates();
        assert(window.menu.size() == 1 && app.hasPrevious());
        assert(!std::remove((stage + name).c_str()));
    }
    put(stage + "manifest.txt", "damaged");
    window.openLauncherUpdates();
    assert(window.menu.size() == 1 && window.menu.hint.find("Invalid") != std::string::npos);
    put(stage + "manifest.txt", manifest);
    auto review = [&] {
        window.openLauncherUpdates();
        assert(window.menu.detail.find(get("expected-tag")) != std::string::npos);
        assert(window.menu.label(0) == "Review staged update");
        window.choose(0);
        assert(window.selected == 1 && window.menu.label(window.selected) == "Cancel");
    };
    review();
    window.choose(window.selected);
    assert(get(menu) == previous && get(plugin) == prevHelper && !app.hasPrevious());
    // A maintenance request can arrive by FTP after the review dialog opened.
    // Even an incomplete transfer should block an update.
    const auto safe = app.root + "/launchiine/safe-mode.txt";
    const auto restore = app.root + "/launchiine/restore-men.txt";
    const std::pair<std::string, std::string> markers[] = {
        {safe, "launchiine safe v1\n"}, {safe, "launch"}, {restore, "pending"}, {menu + ".launchiine-off", "original"}};
    for (const auto &[marker, contents] : markers) {
        review();
        put(marker, contents);
        window.choose(0);
        assert(window.menu.detail.find("recovery markers") != std::string::npos);
        assert(get(menu) == previous && get(plugin) == prevHelper && !app.hasPrevious());
        assert(get(stage + "men.rpx") == fresh && get(stage + "launchiine_helper.wps") == helper);
        assert(get(marker) == contents);
        window.openLauncherUpdates();
        assert(window.menu.size() == 1 && window.menu.hint.find("recovery") != std::string::npos);
        assert(!std::remove(marker.c_str()));
    }
    review();
    // A change beyond the first read block must also fail validation.
    auto damaged = fresh;
    damaged.back() ^= 1;
    put(stage + "men.rpx", damaged);
    window.choose(0);
    assert(window.menu.detail.find("failed verification") != std::string::npos);
    assert(get(menu) == previous && get(plugin) == prevHelper && !app.hasPrevious());
    put(stage + "men.rpx", fresh);
    review();
    window.choose(0);
    assert(window.menu.detail.find("installed") != std::string::npos);
    assert(get(menu) == fresh && get(plugin) == helper);
    assert(get(stage + "previous.rpx") == previous && get(stage + "previous.wps") == prevHelper);
    window.openLauncherUpdates();
    assert(window.menu.size() == 1);
    std::cout << "PASS staged pair through update dialog, default cancel, corruption and byte comparison\n";
}

static void search() {
    constexpr uint64_t id = 0x0005000012345678ULL;
    auto tags = [&](const char *key) { return GamePicker::normalizeForSearch(std::string(SearchTags::platform(id, 0, key)) + " USB"); };
    const auto snes = tags("WUP-P-JAAE");
    assert(GamePicker::Query("@snes world").matches(" super world ", id, "", snes));
    assert(!GamePicker::Query("@nes").matches(" nes world ", id, "", snes));
    assert(!GamePicker::Query("@wii").matches(" wii u ", id, "", tags("WUP-P-ABCD")));
    assert(GamePicker::Query("@usb").matches(" ", id, "", snes));
    const auto local = GamePicker::normalizeForSearch(SearchTags::forGame(SampleTitle{id, 0, "WUP-P-JAAE", "Console"}));
    assert(!GamePicker::Query("@console").matches(" console ", id, "", snes));
    assert(GamePicker::Query("@console").matches(" ", id, "", local));
    assert(!GamePicker::Query("@usb").matches(" ", id, "", local));
    assert(!GamePicker::Query("@nes").sameAs(GamePicker::Query("nes")));
    assert(GamePicker::Query("@nes").sameAs(GamePicker::Query("@NES")));
    assert(GamePicker::Query("@snes JAAE").matches(" ", id, "WUP-P-JAAE", snes));
    assert(GamePicker::Query("@gba").matches(" ", id, "", tags("WUP-P-PAAE")));
    assert(GamePicker::Query("@tg16").matches(" ", id, "", tags("WUP-P-PNME")));
    assert(SearchTags::platform(id, 0x8000002e, "") == "wii vwii");
    assert(SearchTags::platform(0x0005000F12345678ULL, 0, "WUP-P-VXYZ") == "homebrew app");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    boot(std::string(argv[1]) + "/startup");
    trace(std::string(argv[1]) + "/trace");
    usbTrace(std::string(argv[1]) + "/usb");
    update(std::string(argv[1]) + "/staged");
    search();
    pairedUpdateDialog();
    std::cout << "PASS startup recovery, staged updates, rollback, platform filters\n";
}
