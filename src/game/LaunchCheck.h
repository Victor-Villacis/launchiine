#pragma once

#include <coreinit/mcp.h>
#include <cstdint>
#include <cstring>

extern "C" int32_t ACPCheckTitleLaunchByTitleListTypeEx(MCPTitleListType *title, uint32_t unk);

namespace LaunchCheck {
    // A failed check must leave the menu usable. Only call the handoff once the
    // record has been verified, with the MCP handle closed before any switch.
    template<typename Handoff>
    bool installed(uint64_t id, Handoff handoff) {
        int32_t handle = MCP_Open();
        if (handle < 0) {
            return false;
        }
        MCPTitleListType title{};
        auto result = MCP_GetTitleInfo(handle, id, &title);
        MCP_Close(handle);
        if (result != 0 || title.titleId != id) {
            return false;
        }
        handoff(title);
        return true;
    }

    template<typename Handoff>
    bool homebrew(uint64_t id, MCPTitleListType title, Handoff handoff) {
        if (title.titleId != id || !title.path[0] || !std::memchr(title.path, 0, sizeof(title.path))) {
            return false;
        }
        // Aroma may change this copy while preparing the homebrew loader.
        if (ACPCheckTitleLaunchByTitleListTypeEx(&title, 0) != 0 || !title.path[0] || !std::memchr(title.path, 0, sizeof(title.path))) {
            return false;
        }
        handoff(title.path, std::strlen(title.path));
        return true;
    }
} // namespace LaunchCheck
