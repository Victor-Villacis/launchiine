#pragma once
#include "game/QuickSettings.h"
#include <cmath>

namespace Plaza {
    using World = QuickSettings::World;
    // File IDs are independent of the order of choices in the console UI.
    constexpr World sceneFor(World setting, bool custom, unsigned id) {
        if (setting != World::Automatic) return setting;
        if (custom) {
            if (id == 1) return World::Market;
            if (id == 2) return World::Sky;
            if (id == 3) return World::Night;
        }
        return World::Courtyard;
    }

    constexpr const char *scenery(World scene, bool dark) {
        switch (scene) {
            case World::Market:
                return "market";
            case World::Sky:
                return "sky";
            case World::Night:
                return "night";
            default:
                return dark ? "evening" : "courtyard";
        }
    }

    constexpr const char *decoration(World scene) {
        switch (scene) {
            case World::Market:
                return "sails";
            case World::Sky:
                return "airship_cozy";
            case World::Night:
                return "wish_sky_lantern";
            default:
                return nullptr;
        }
    }

    struct Detail {
        float x, y, degrees;
    };

    // One local detail, always clear of the caption and icon hit areas.
    // All periods divide the plaza's existing 3600-tick cycle.
    inline Detail placement(World scene, unsigned frame) {
        constexpr float tau = 6.283185307f;
        if (scene == World::Market) return {469.f, 296.f, float(frame % 1200) * -.3f};
        if (scene == World::Sky) {
            const float phase = float(frame % 1200) * tau / 1200.f;
            return {453.f + 51.f * std::sin(phase), 290.f + 9.f * std::sin(phase * 2), 0.f};
        }
        const float phase = float(frame % 720) * tau / 720.f;
        return {-385.f + 14.f * std::cos(phase), 297.f + 15.f * std::sin(phase), 0.f};
    }
} // namespace Plaza
