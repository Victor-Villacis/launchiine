#pragma once

#include "WiiDisplay.h"
#include <coreinit/mcp.h>
#include <cstdint>
#include <functional>
#include <optional>

namespace TitleLauncher {
    enum class Applet { None,
                        Menu,
                        Browser,
                        EShop,
                        Downloads,
                        Miiverse,
                        Friends,
                        TVii };
    Applet appletFor(uint64_t id);
    const char *appletName(Applet applet);

    enum class Route { Installed,
                       Wii,
                       Homebrew,
                       Applet,
                       Missing,
                       UnknownMetadata };

    // Keep the decision and the exact record together across the display prompt.
    // A retry always builds a new plan.
    struct Plan {
        uint64_t id;
        MCPTitleListType record;
        Route route;
    };
    Plan inspect(uint64_t id, const MCPTitleListType &cached);

    // A handoff means the OS was asked to launch. Its final outcome is unknown.
    enum class Result {
        HandoffRequested,
        ResumeMenu,
        Unavailable,
        TitleChanged,
        MetadataUnavailable,
        DisplayUnavailable,
        HomebrewUnavailable,
        Busy,
        StorageNotReady
    };
    const char *failureReason(Result result);

    // Only a full handoff may stop the worker threads. Applets return to the menu.
    Result launch(const Plan &plan, const std::function<void()> &prepare, std::optional<WiiDisplay::Option> display = {});
} // namespace TitleLauncher
