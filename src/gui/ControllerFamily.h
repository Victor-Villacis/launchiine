#pragma once

// Include after the platform's WPAD definitions.
namespace ControllerFamily {
    // A MotionPlus Remote may be reported with or without the adapter.
    // Never decode buttons using an old attachment's union layout.
    inline int of(int type) {
        switch (type) {
            case WPAD_EXT_CORE:
            case WPAD_EXT_MPLUS:
                return WPAD_EXT_CORE;
            case WPAD_EXT_NUNCHUK:
            case WPAD_EXT_MPLUS_NUNCHUK:
                return WPAD_EXT_NUNCHUK;
            case WPAD_EXT_CLASSIC:
            case WPAD_EXT_MPLUS_CLASSIC:
                return WPAD_EXT_CLASSIC;
            case WPAD_EXT_PRO_CONTROLLER:
                return WPAD_EXT_PRO_CONTROLLER;
            default:
                return -1;
        }
    }
} // namespace ControllerFamily
