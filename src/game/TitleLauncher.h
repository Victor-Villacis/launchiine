#pragma once

#include <coreinit/mcp.h>
#include <cstdint>
#include <functional>

// Synchronous platform boundary. A handoff means that a launch was requested,
// not that the OS successfully ran the title. Applets return to this menu.
namespace TitleLauncher {
    enum class Result {
        HandoffRequested,
        ResumeMenu,
        Unavailable
    };

    bool isWii(const MCPTitleListType &record);

    // Invoke prepare only after successful preflight and before a full handoff.
    // Installed games use a fresh MCP record. Homebrew needs the original one.
    Result launch(uint64_t id, const MCPTitleListType &record, const std::function<void()> &prepare);
} // namespace TitleLauncher
