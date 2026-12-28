// Extra OS boundaries when linking the real title loader, dispatcher and
// Wii display module as independent translation units. All I/O is in memory.
#pragma once

#include "platform.h"

namespace boundary {
    inline MCPTitleListType current{};
    inline uint64_t dispatched = 0;
    inline std::string calls;
    inline int32_t screen = -1, controller = -1;

    inline void reset(const MCPTitleListType &record) {
        current    = record;
        dispatched = 0;
        calls.clear();
        screen = controller = -1;
        sim::writes.clear();
        sim::customizeMetadata = {};
        sim::filesAvailableAt  = 0;
    }

    inline int32_t setController(int32_t enabled) {
        controller = enabled;
        calls += "controller ";
        return 0;
    }
    inline int32_t setScreen(int32_t mode) {
        screen = mode;
        calls += "screen ";
        return 0;
    }
    inline int32_t checkScreen() {
        calls += "check ";
        return 0;
    }
} // namespace boundary

using OSDynLoad_Module      = void *;
constexpr int OS_DYNLOAD_OK = 0;
inline int OSDynLoad_Acquire(const char *name, OSDynLoad_Module *module) {
    assert(std::strcmp(name, "nn_cmpt.rpl") == 0);
    *module = &boundary::current;
    return OS_DYNLOAD_OK;
}
inline int OSDynLoad_FindExport(OSDynLoad_Module module, int, const char *name, void **out) {
    assert(module == &boundary::current);
    if (!std::strcmp(name, "CMPTAcctSetDrcCtrlEnabled")) {
        *out = reinterpret_cast<void *>(&boundary::setController);
    } else if (!std::strcmp(name, "CMPTAcctSetScreenType")) {
        *out = reinterpret_cast<void *>(&boundary::setScreen);
    } else if (!std::strcmp(name, "CMPTCheckScreenState")) {
        *out = reinterpret_cast<void *>(&boundary::checkScreen);
    } else {
        return -1;
    }
    return OS_DYNLOAD_OK;
}

inline int32_t MCP_GetTitleInfo(int handle, uint64_t, MCPTitleListType *out) {
    assert(handle == 5 && sim::opens == 1);
    *out = boundary::current;
    return 0;
}

constexpr int32_t ACP_RESULT_BUSY                  = -1300;
constexpr int32_t ACP_RESULT_USB_STORAGE_NOT_READY = -1301;
constexpr int ACP_RESULT_USB_MEDIA_NOT_READY       = -2105;
inline int32_t ACPAssignTitlePatch(MCPTitleListType *title) {
    assert(!sim::opens && title->titleId == boundary::current.titleId);
    boundary::calls += "patch ";
    return 0;
}
inline void SYSLaunchTitle(uint64_t id) {
    boundary::calls += "native";
    boundary::dispatched = id;
}
inline void _SYSLaunchTitleWithStdArgsInNoSplash(uint64_t id, void *) {
    boundary::calls += "wii";
    boundary::dispatched = id;
}

// An installed game must never reach an applet or homebrew path.
extern "C" inline int32_t ACPCheckTitleLaunchByTitleListTypeEx(MCPTitleListType *, uint32_t) { std::abort(); }
extern "C" inline int32_t _SYSLaunchTitleByPathFromLauncher(const char *, uint32_t) { std::abort(); }
extern "C" inline int32_t SYSSwitchToBrowser(void *) { std::abort(); }
extern "C" inline void SYSSwitchToEShop() { std::abort(); }
extern "C" inline int32_t _SYSSwitchTo(uint32_t) { std::abort(); }
