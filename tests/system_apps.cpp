// Test the menu through WUT-shaped doubles. The resolver issues synthetic
// regional IDs so this test cannot accidentally depend on a fixed US ID.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

struct MCPTitleListType {
    uint64_t titleId;
    uint32_t appType;
};
enum SYSTEM_APP_ID {
    SYSTEM_APP_ID_SYSTEM_SETTINGS   = 1,
    SYSTEM_APP_ID_PARENTAL_CONTROLS = 2,
    SYSTEM_APP_ID_MII_MAKER         = 4,
    SYSTEM_APP_ID_DAILY_LOG         = 6,
    SYSTEM_APP_ID_NOTIFICATIONS     = 7,
};
constexpr uint32_t MCP_APP_TYPE_SYSTEM_SETTINGS = 0x90000022, MCP_APP_TYPE_SYSTEM_APPS = 0x90000020;
static std::map<SYSTEM_APP_ID, uint64_t> ids;

uint64_t _SYSGetSystemApplicationTitleId(SYSTEM_APP_ID app) {
    return ids.at(app);
}

#include "menu/SystemApps.h"

constexpr uint64_t menuId = 0x0005001010040100ULL, download = 0x000500301001810AULL;
namespace TitleLauncher {
    Applet appletFor(uint64_t id) {
        if (id == menuId) return Applet::Menu;
        if (id == download) return Applet::Downloads;
        return Applet::None;
    }
    const char *appletName(Applet applet) {
        assert(applet == Applet::Downloads);
        return "Download Management";
    }
} // namespace TitleLauncher

struct Window {
    uint64_t launched = 0, settings = 0;
    int pairs = 0, switched = 0, backs = 0;
    std::string guide;
    MenuActions dialog;
    int32_t focus = 0;
    std::vector<MCPTitleListType> records;

    void show(MenuActions items, int32_t row = 0) {
        focus  = row;
        dialog = std::move(items).page(focus, [this](MenuActions page, int32_t index) {
            show(std::move(page), index);
        });
    }
    void open() {
        std::vector<MCPTitleListType *> titles;
        for (auto &r : records) titles.push_back(&r);
        show(SystemApps::build(
                titles, [this](uint64_t id) { launched = id; },
                [this](SystemApps::Guide g) {
                    guide = g.label;
                    settings = g.settings;
                    show(SystemApps::confirm(
                                 g, [this](uint64_t id) { launched = id; }, [this] { ++switched; }, [this] { ++backs; open(); }),
                         g.initialRow());
                },
                [this] { ++pairs; }));
    }
    int find(const std::string &label) {
        for (size_t i = 0; i < dialog.size(); ++i) {
            if (dialog.label(i).find(label) == 0) return static_cast<int>(i);
        }
        return -1;
    }
    void guided(const std::string &label) {
        for (int i = 0; find(label) < 0 && i < 8; ++i) select("Next");
        select(label);
    }
    void select(const std::string &label) {
        int index = find(label);
        assert(index >= 0);
        auto action = dialog.take(index);
        dialog      = {};
        action();
    }
};

static void region(int region) {
    Window w;
    for (auto app : {SYSTEM_APP_ID_MII_MAKER, SYSTEM_APP_ID_SYSTEM_SETTINGS, SYSTEM_APP_ID_NOTIFICATIONS,
                     SYSTEM_APP_ID_DAILY_LOG, SYSTEM_APP_ID_PARENTAL_CONTROLS}) {
        const auto id = 0x00050010FFAA0000ULL | (region << 8) | app;
        ids[app]      = id;
        w.records.push_back({id, app == SYSTEM_APP_ID_SYSTEM_SETTINGS ? MCP_APP_TYPE_SYSTEM_SETTINGS : MCP_APP_TYPE_SYSTEM_APPS});
    }
    w.records.push_back({download, 0xD0000019});
    w.open();
    w.select("Mii Maker");
    assert(w.launched == ids[SYSTEM_APP_ID_MII_MAKER]);
    w.open();
    w.select("System Settings");
    assert(w.launched == ids[SYSTEM_APP_ID_SYSTEM_SETTINGS]);
    w.open();
    w.select("Next");
    w.select("Pair controllers");
    assert(w.pairs == 1);
    w.open();
    w.select("Next");
    w.select("Daily Log");
    assert(w.launched == ids[SYSTEM_APP_ID_DAILY_LOG]);
    w.open();
    w.select("Next");
    w.select("Parental Controls");
    assert(w.launched == ids[SYSTEM_APP_ID_PARENTAL_CONTROLS]);
    w.open();
    w.select("Next");
    w.select("Next");
    w.select("Notifications");
    assert(w.launched == ids[SYSTEM_APP_ID_NOTIFICATIONS]);
    for (auto guide : {SystemApps::Data, SystemApps::QuickStart}) {
        w.launched = 0;
        w.open();
        w.guided(guide.label);
        assert(w.settings == ids[SYSTEM_APP_ID_SYSTEM_SETTINGS] && w.dialog.label(0) == "Open System Settings");
        assert(w.dialog.label(w.focus) == "Cancel" && !w.switched && !w.launched);
        w.select("Cancel");
        assert(!w.switched && !w.launched);
        w.guided(guide.label);
        w.select("Open System Settings");
        assert(w.launched == ids[SYSTEM_APP_ID_SYSTEM_SETTINGS] && !w.switched);
    }
    w.open();
    w.select("Next");
    w.select("Next");
    w.records.clear(); // Releasing a snapshot must not invalidate a callback.
    w.select("Download Management");
    assert(w.launched == download);

    // Original-menu destinations do not attempt a launch on the first press.
    w.launched = 0;
    for (auto guide : {SystemApps::Wii, SystemApps::User, SystemApps::Plaza, SystemApps::Discs, SystemApps::Data, SystemApps::QuickStart, SystemApps::Accounts}) {
        w.open();
        w.guided(guide.label);
        assert(!w.settings && w.dialog.label(0) == "Open original Wii U Menu once");
        assert(w.guide == guide.label && !w.dialog.detail.empty() && !w.dialog.hint.empty());
        assert(w.dialog.label(w.focus) == "Cancel" && w.switched == 0);
        w.select("Cancel");
        w.guided(guide.label);
        auto back = std::move(w.dialog.back);
        w.dialog  = {};
        back();
    }
    assert(w.backs == 16 && !w.launched && !w.switched);
    w.guided(SystemApps::Home.label);
    assert(w.dialog.size() == 1 && w.dialog.label(w.focus) == "Back" && w.dialog.detail.find("HOME") != std::string::npos);
    w.select("Back");
    assert(w.backs == 17 && !w.launched && !w.switched);
    w.select("Wii Menu");
    assert(w.dialog.detail.find("Wii Remote") != std::string::npos);
    w.select("Open original");
    assert(w.switched == 1 && !w.launched);
    w.open();
    w.guided(SystemApps::Data.label);
    w.select("Open original");
    assert(w.switched == 2 && !w.launched);
}

int main() {
    for (int r = 0; r < 3; ++r) region(r);
    Window w;
    for (auto invalid : {0ULL, 0x0005000012345678ULL, 0x0005000F11223344ULL, 0x000500301001810AULL, 0x0005001010040100ULL}) {
        ids[SYSTEM_APP_ID_MII_MAKER]       = invalid;
        ids[SYSTEM_APP_ID_SYSTEM_SETTINGS] = invalid;
        w.records                          = {{invalid, MCP_APP_TYPE_SYSTEM_APPS}, {invalid, MCP_APP_TYPE_SYSTEM_SETTINGS}};
        w.open();
        assert(w.find("System Settings") < 0 && w.find("Mii Maker") < 0);
    }
    ids[SYSTEM_APP_ID_MII_MAKER] = 0x00050010FFAA0004ULL;
    w.records                    = {{ids[SYSTEM_APP_ID_MII_MAKER], 0x80000000}};
    w.open();
    assert(w.find("Mii Maker") < 0);
    w.records.clear();
    w.open();
    assert(w.find("Mii Maker") < 0);
    std::puts("System apps PASS (regional IDs, scans, applets, pagination, original-menu confirmations and cancellation)");
}
