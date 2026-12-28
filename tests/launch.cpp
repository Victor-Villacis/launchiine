#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

struct MCPTitleListType {
    uint64_t titleId;
    char path[56];
};
static int handle = 6, lookups, closed, checks, launches, status;
static uint64_t returned;
int MCP_Open() { return handle; }
int MCP_GetTitleInfo(int h, uint64_t, MCPTitleListType *out) {
    assert(h >= 0 && h == handle);
    ++lookups;
    out->titleId = returned;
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
#include "game/LaunchCheck.h"

int main() {
    constexpr uint64_t game = 0x0005000010007000ULL;
    auto start = [&](const MCPTitleListType &t) {
        assert(t.titleId == game && closed == lookups);
        ++launches;
    };
    handle = -7;
    assert(!LaunchCheck::installed(game, start) && !lookups && !closed);
    handle = 4;
    assert(!LaunchCheck::installed(game, start)); // wrong title
    returned = game;
    status = -1;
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
    puts("PASS launch preflight, blocked handoffs and retry");
}
