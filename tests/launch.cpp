#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

struct MCPTitleListType {
    uint64_t titleId;
    char path[56];
    uint32_t appType = 0;
};
static bool wii;
static int handle = 6, lookups, closed, checks, launches, status;
static uint64_t returned;
int MCP_Open() { return handle; }
int MCP_GetTitleInfo(int h, uint64_t, MCPTitleListType *out) {
    assert(h >= 0 && h == handle);
    ++lookups;
    out->titleId = returned;
    out->appType = wii ? 123 : 0;
    memset(out->path, 'x', sizeof(out->path));
    return status;
}
void MCP_Close(int h) {
    assert(h == handle && h >= 0);
    ++closed;
}
extern "C" int32_t ACPCheckTitleLaunchByTitleListTypeEx(MCPTitleListType *info, uint32_t) {
    ++checks;
    if (status == 99) {
        memset(info->path, 'a', sizeof(info->path));
        return 0;
    }
    strcpy(info->path, "prepared");
    return status;
}
// The platform boundary records the order of calls instead of launching.
#include <string>
static std::string calls;
static unsigned applet;
#define DEBUG_FUNCTION_LINE(...) ((void) 0)
extern "C" int32_t SYSSwitchToBrowser(void *) {
    calls += "browser";
    return 0;
}
extern "C" int32_t SYSSwitchToEShop(void *) {
    calls += "eshop";
    return 0;
}
extern "C" int32_t _SYSSwitchTo(uint32_t id) {
    applet = id;
    calls += "applet";
    return 0;
}
extern "C" int32_t _SYSLaunchTitleByPathFromLauncher(const char *path, uint32_t length) {
    assert(std::string(path, length) == "prepared");
    calls += "path";
    return 0;
}
void ACPAssignTitlePatch(MCPTitleListType *title) {
    assert(title->titleId == returned);
    calls += "assign ";
}
void SYSLaunchTitle(uint64_t id) {
    assert(id == returned);
    calls += "game";
}
void _SYSLaunchTitleWithStdArgsInNoSplash(uint64_t id, void *) {
    assert(id == returned);
    calls += "wii";
}

#include "game/TitleLauncher.cpp"
bool WiiDisplay::isWiiTitle(uint64_t id, uint32_t type, const char *path) {
    assert(id == returned && std::strlen(path) == sizeof(MCPTitleListType::path));
    return type == 123;
}

static void testRoutes() {
    using TitleLauncher::Result;
    auto prepare = [] {
        assert(lookups == closed);
        calls += "prepare ";
    };
    const int before  = lookups;
    auto expectApplet = [&](uint64_t id, const char *expected, unsigned pfid = 0) {
        calls.clear();
        applet = 0;
        assert(TitleLauncher::launch(id, {}, prepare) == Result::ResumeMenu);
        assert(calls == expected && applet == pfid && lookups == before);
    };
    for (auto region : {0, 0x100, 0x200}) {
        expectApplet(0x0005001010040000ULL + region, "");
        expectApplet(0x000500301001200AULL + region, "browser");
        expectApplet(0x000500301001400AULL + region, "eshop");
        expectApplet(0x000500301001800AULL + region, "applet", 12);
        expectApplet(0x000500301001600AULL + region, "applet", 9);
        expectApplet(0x000500301001500AULL + region, "applet", 11);
        expectApplet(0x000500301001300AULL + region, "applet", 3);
    }

    calls.clear();
    constexpr auto id = 0x0005000010007000ULL;
    returned          = id + 1;
    assert(TitleLauncher::launch(id, {}, prepare) == Result::Unavailable && calls.empty());
    returned = id;
    assert(TitleLauncher::launch(id, {}, prepare) == Result::HandoffRequested && calls == "prepare assign game");
    calls.clear();
    wii = true;
    assert(TitleLauncher::launch(id, {}, prepare) == Result::HandoffRequested && calls == "prepare assign wii");
    calls.clear();
    wii      = false;
    returned = 0x000500301001230AULL; // outside the known browser regions
    assert(TitleLauncher::launch(returned, {}, prepare) == Result::HandoffRequested && calls == "prepare assign game");

    calls.clear();
    MCPTitleListType app{0x0005000F10007000ULL, "original"};
    status = -1;
    assert(TitleLauncher::launch(app.titleId, app, prepare) == Result::Unavailable && calls.empty());
    status = 0;
    assert(TitleLauncher::launch(app.titleId, app, prepare) == Result::HandoffRequested && calls == "prepare path");
    assert(std::strcmp(app.path, "original") == 0);
}

int main() {
    constexpr uint64_t game = 0x0005000010007000ULL;
    auto start              = [&](const MCPTitleListType &t) {
        assert(t.titleId == game && closed == lookups);
        ++launches;
    };
    handle = -7;
    assert(!LaunchCheck::installed(game, start) && !lookups && !closed);
    handle = 4;
    assert(!LaunchCheck::installed(game, start)); // wrong title
    returned = game;
    status   = -1;
    assert(!LaunchCheck::installed(game, start) && launches == 0 && closed == 2);
    status = 0;
    assert(LaunchCheck::installed(game, start) && launches == 1 && closed == 3);

    constexpr uint64_t app = 0x0005000F10007000ULL;
    MCPTitleListType rec{app, {}};
    auto run = [](const char *path, uint32_t size) {
        assert(std::strcmp(path, "prepared") == 0 && size == 8);
        ++launches;
    };
    assert(!LaunchCheck::homebrew(app, rec, run));
    memset(rec.path, 'x', sizeof(rec.path));
    assert(!LaunchCheck::homebrew(app, rec, run));
    strcpy(rec.path, "original");
    assert(!LaunchCheck::homebrew(app + 1, rec, run) && checks == 0);
    status = -1;
    assert(!LaunchCheck::homebrew(app, rec, run));
    status = 99;
    assert(!LaunchCheck::homebrew(app, rec, run) && launches == 1);
    status = 0;
    assert(LaunchCheck::homebrew(app, rec, run) && launches == 2 && checks == 3);
    assert(strcmp(rec.path, "original") == 0);
    testRoutes();
    puts("PASS launch preflight, regional applets, installed and homebrew handoffs, failures and retry");
}
