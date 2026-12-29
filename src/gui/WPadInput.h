#pragma once

#include <cstddef>
#include <cstdint>

// KPAD occasionally has no new reading. Retain a held button across brief
// gaps without replaying its press, then require a fresh baseline after a
// dropout, reconnection or extension change.
class WirelessSamples {
public:
    void disconnect() { *this = {}; }
    bool changed(int type) const { return extension != type; }
    bool hasReport() const { return extension >= 0; }
    bool stale() const { return misses == LIMIT; }

    bool missing() {
        pressed = released = 0;
        if (misses < LIMIT) ++misses;
        if (misses == LIMIT) held = 0;
        return misses == LIMIT;
    }

    void read(int type, uint32_t buttons) {
        const bool reset = changed(type) || stale();
        pressed          = reset ? 0 : buttons & ~held;
        released         = reset ? 0 : held & ~buttons;
        extension        = type;
        held             = buttons;
        misses           = 0;
    }

    static bool validPosition(int valid, float x, float y) {
        return (valid == 1 || valid == 2) && x >= -1.0f && x <= 1.0f && y >= -1.0f && y <= 1.0f;
    }

    uint32_t held = 0, pressed = 0, released = 0;

private:
    static constexpr int LIMIT = 3;
    int extension              = -1;
    int misses                 = 0;
};

#ifdef __WIIU__
#include "system/Controllers.h"
#include <gui/GuiController.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>

// Exported by the pinned WUT import library before its header declared it.
extern "C" void KPADEnableDPD(KPADChan channel);
#endif

#if defined(__WIIU__) || defined(LAUNCHIINE_WPAD_FIXTURE)
#include "ControllerFamily.h"
/**
 * Wireless controllers: Wii Remote (alone or with Nunchuk), Classic Controller (Pro) and
 * Wii U Pro Controller, mapped to the GamePad's buttons.
 *
 * Replaces libgui's WPadController, which read the Pro Controller's buttons with the Classic
 * Controller's bit layout, ignored the sticks and read the 3rd controller on the wrong channel.
 *
 * Wii Remote, like in the Wii U Menu: D-pad, A, B, 1 = X (switch screens), - and + = L and R
 * (pages), 2 = Y (move / new folder). HOME opens the system's HOME Menu (the system keeps it);
 * B on the main grid opens the launchiine menu instead (MainWindow). Nunchuk: the stick moves too.
 */
class WPadInput : public GuiController {
public:
    explicit WPadInput(int32_t channel)
        : GuiController(channel) { hidePointer(); }

    // Drop the old controller's pending edges and model before sampling
    // after a foreground transition or a change on this WPAD channel.
    void resetInput() {
        Controllers::disconnect(chanIdx - 1);
        samples.disconnect();
        probedType = -1;
        remote     = false;
        data       = {};
        hidePointer();
        lastData      = data;
        discontinuity = true;
        freshDevice   = false;
    }

    // Read even when update() returns false or UI input is temporarily
    // blocked. A Remote must never inherit an old pointed confirmation.
    bool takeDiscontinuity() {
        const bool result = discontinuity;
        discontinuity     = false;
        return result;
    }

    // Only a new, validated device report can restore the active pad's
    // labels. Losing IR tracking alone must not repeat the model query.
    bool restoreLabels(int lastChannel) {
        if (!freshDevice) return false;
        freshDevice       = false;
        const int channel = static_cast<int>(chanIdx) - 1;
        if (channel < 0 || channel >= 4 || channel != lastChannel) return false;
        Controllers::activate(channel);
        return Controllers::get(channel).connected;
    }

    bool update(int32_t width, int32_t height) override {
        freshDevice = false;
        lastData    = data;
        auto chan   = (WPADChan) (chanIdx - 1); // CHANNEL_2..5 -> WPAD_CHAN_0..3
        WPADExtensionType type;
        if (WPADProbe(chan, &type) != 0) {
            if (probedType >= 0) resetInput();
            else
                Controllers::disconnect(chanIdx - 1);
            return false;
        }
        // A physical extension change can precede the next KPAD packet.
        // Invalidate the old buttons immediately, even on a read gap.
        if (probedType != static_cast<int>(type)) {
            resetInput();
            probedType = static_cast<int>(type);
        }

        KPADStatus status{};
        if (KPADRead(chan, &status, 1) <= 0 || status.error != 0) {
            const bool wasStale = samples.stale();
            if (samples.missing() && !wasStale) {
                Controllers::disconnect(chanIdx - 1);
                discontinuity = true;
                hidePointer();
            }
        } else if (ControllerFamily::of(type) < 0 || ControllerFamily::of(type) != ControllerFamily::of(status.extensionType)) {
            // KPAD may deliver several buffered packets from the old
            // extension. Do not interpret its union until both agree.
            if (samples.hasReport()) {
                resetInput();
                probedType = static_cast<int>(type);
            }
        } else {
            remote = status.extensionType == WPAD_EXT_CORE || status.extensionType == WPAD_EXT_MPLUS ||
                     status.extensionType == WPAD_EXT_NUNCHUK || status.extensionType == WPAD_EXT_MPLUS_NUNCHUK;
            if (samples.changed(status.extensionType) || samples.stale()) {
                // Attaching a Classic Controller does not unpair the Remote.
                Controllers::disconnect(chanIdx - 1);
                discontinuity = true;
                freshDevice   = true;
                data          = {};
                hidePointer();
                lastData = data;
                if (remote) KPADEnableDPD(chan);
            }
            Controllers::observeCharging(chanIdx - 1, status.extensionType == WPAD_EXT_PRO_CONTROLLER && status.pro.charging == 1);
            samples.read(status.extensionType, mapButtons(status));
            if (remote && WirelessSamples::validPosition(status.posValid, status.pos.x, status.pos.y)) {
                data.validPointer = true;
                data.x            = (width >> 1) * status.pos.x;
                data.y            = (height >> 1) * (-status.pos.y);
                const float x = status.angle.x, y = status.angle.y;
                data.pointerAngle = x >= -1.0f && x <= 1.0f && y >= -1.0f && y <= 1.0f ? (1.0f - x) * (y > 0.0f ? 90.0f : -90.0f) : 0.0f;
            } else {
                if (data.validPointer) discontinuity = true;
                hidePointer();
            }
        }
        data.buttons_h = samples.held;
        data.buttons_d = samples.pressed;
        data.buttons_r = samples.released;
        return true;
    }

    //! Wii Remote (with or without Nunchuk): it has other buttons than the GamePad
    static constexpr int32_t OFF_SCREEN = -100000;

    bool isWiiRemote() const {
        return remote;
    }

private:
    void hidePointer() {
        // libgui can hit-test x/y even without a valid pointer.
        data.validPointer = false;
        data.x = data.y   = OFF_SCREEN;
        data.pointerAngle = 0.0f;
    }

    struct Mapping {
        uint32_t from;
        uint32_t to;
    };

    template<size_t N>
    static uint32_t map(uint32_t buttons, const Mapping (&table)[N]) {
        uint32_t result = 0;
        for (auto &entry : table) {
            if (buttons & entry.from) {
                result |= entry.to;
            }
        }
        return result;
    }

    static uint32_t mapButtons(const KPADStatus &status) {
        switch (status.extensionType) {
            case WPAD_EXT_PRO_CONTROLLER: {
                static const Mapping table[] = {
                        {WPAD_PRO_BUTTON_UP, GuiTrigger::BUTTON_UP},
                        {WPAD_PRO_BUTTON_DOWN, GuiTrigger::BUTTON_DOWN},
                        {WPAD_PRO_BUTTON_LEFT, GuiTrigger::BUTTON_LEFT},
                        {WPAD_PRO_BUTTON_RIGHT, GuiTrigger::BUTTON_RIGHT},
                        {WPAD_PRO_BUTTON_A, GuiTrigger::BUTTON_A},
                        {WPAD_PRO_BUTTON_B, GuiTrigger::BUTTON_B},
                        {WPAD_PRO_BUTTON_X, GuiTrigger::BUTTON_X},
                        {WPAD_PRO_BUTTON_Y, GuiTrigger::BUTTON_Y},
                        {WPAD_PRO_TRIGGER_L, GuiTrigger::BUTTON_L},
                        {WPAD_PRO_TRIGGER_R, GuiTrigger::BUTTON_R},
                        {WPAD_PRO_TRIGGER_ZL, GuiTrigger::BUTTON_ZL},
                        {WPAD_PRO_TRIGGER_ZR, GuiTrigger::BUTTON_ZR},
                        {WPAD_PRO_BUTTON_PLUS, GuiTrigger::BUTTON_PLUS},
                        {WPAD_PRO_BUTTON_MINUS, GuiTrigger::BUTTON_MINUS},
                        {WPAD_PRO_BUTTON_HOME, GuiTrigger::BUTTON_HOME},
                        {WPAD_PRO_STICK_L_EMULATION_UP, GuiTrigger::STICK_L_UP},
                        {WPAD_PRO_STICK_L_EMULATION_DOWN, GuiTrigger::STICK_L_DOWN},
                        {WPAD_PRO_STICK_L_EMULATION_LEFT, GuiTrigger::STICK_L_LEFT},
                        {WPAD_PRO_STICK_L_EMULATION_RIGHT, GuiTrigger::STICK_L_RIGHT},
                        {WPAD_PRO_STICK_R_EMULATION_UP, GuiTrigger::STICK_R_UP},
                        {WPAD_PRO_STICK_R_EMULATION_DOWN, GuiTrigger::STICK_R_DOWN},
                        {WPAD_PRO_STICK_R_EMULATION_LEFT, GuiTrigger::STICK_R_LEFT},
                        {WPAD_PRO_STICK_R_EMULATION_RIGHT, GuiTrigger::STICK_R_RIGHT},
                };
                return map(status.pro.hold, table);
            }
            case WPAD_EXT_CLASSIC:
            case WPAD_EXT_MPLUS_CLASSIC: {
                static const Mapping table[] = {
                        {WPAD_CLASSIC_BUTTON_UP, GuiTrigger::BUTTON_UP},
                        {WPAD_CLASSIC_BUTTON_DOWN, GuiTrigger::BUTTON_DOWN},
                        {WPAD_CLASSIC_BUTTON_LEFT, GuiTrigger::BUTTON_LEFT},
                        {WPAD_CLASSIC_BUTTON_RIGHT, GuiTrigger::BUTTON_RIGHT},
                        {WPAD_CLASSIC_BUTTON_A, GuiTrigger::BUTTON_A},
                        {WPAD_CLASSIC_BUTTON_B, GuiTrigger::BUTTON_B},
                        {WPAD_CLASSIC_BUTTON_X, GuiTrigger::BUTTON_X},
                        {WPAD_CLASSIC_BUTTON_Y, GuiTrigger::BUTTON_Y},
                        {WPAD_CLASSIC_BUTTON_L, GuiTrigger::BUTTON_L},
                        {WPAD_CLASSIC_BUTTON_R, GuiTrigger::BUTTON_R},
                        {WPAD_CLASSIC_BUTTON_ZL, GuiTrigger::BUTTON_ZL},
                        {WPAD_CLASSIC_BUTTON_ZR, GuiTrigger::BUTTON_ZR},
                        {WPAD_CLASSIC_BUTTON_PLUS, GuiTrigger::BUTTON_PLUS},
                        {WPAD_CLASSIC_BUTTON_MINUS, GuiTrigger::BUTTON_MINUS},
                        {WPAD_CLASSIC_BUTTON_HOME, GuiTrigger::BUTTON_HOME},
                        {WPAD_CLASSIC_STICK_L_EMULATION_UP, GuiTrigger::STICK_L_UP},
                        {WPAD_CLASSIC_STICK_L_EMULATION_DOWN, GuiTrigger::STICK_L_DOWN},
                        {WPAD_CLASSIC_STICK_L_EMULATION_LEFT, GuiTrigger::STICK_L_LEFT},
                        {WPAD_CLASSIC_STICK_L_EMULATION_RIGHT, GuiTrigger::STICK_L_RIGHT},
                        {WPAD_CLASSIC_STICK_R_EMULATION_UP, GuiTrigger::STICK_R_UP},
                        {WPAD_CLASSIC_STICK_R_EMULATION_DOWN, GuiTrigger::STICK_R_DOWN},
                        {WPAD_CLASSIC_STICK_R_EMULATION_LEFT, GuiTrigger::STICK_R_LEFT},
                        {WPAD_CLASSIC_STICK_R_EMULATION_RIGHT, GuiTrigger::STICK_R_RIGHT},
                };
                return map(status.classic.hold, table) | ((status.hold & WPAD_BUTTON_HOME) ? static_cast<uint32_t>(GuiTrigger::BUTTON_HOME) : 0u);
            }
            case WPAD_EXT_CORE:
            case WPAD_EXT_MPLUS:
            case WPAD_EXT_NUNCHUK:
            case WPAD_EXT_MPLUS_NUNCHUK: {
                //! Wii Remote held upright, like in the Wii U Menu
                static const Mapping remote[] = {
                        {WPAD_BUTTON_UP, GuiTrigger::BUTTON_UP},
                        {WPAD_BUTTON_DOWN, GuiTrigger::BUTTON_DOWN},
                        {WPAD_BUTTON_LEFT, GuiTrigger::BUTTON_LEFT},
                        {WPAD_BUTTON_RIGHT, GuiTrigger::BUTTON_RIGHT},
                        {WPAD_BUTTON_A, GuiTrigger::BUTTON_A},
                        {WPAD_BUTTON_B, GuiTrigger::BUTTON_B},
                        {WPAD_BUTTON_1, GuiTrigger::BUTTON_X},
                        {WPAD_BUTTON_2, GuiTrigger::BUTTON_Y},
                        {WPAD_BUTTON_MINUS, GuiTrigger::BUTTON_L},
                        {WPAD_BUTTON_PLUS, GuiTrigger::BUTTON_R},
                        {WPAD_BUTTON_HOME, GuiTrigger::BUTTON_HOME},
                };
                uint32_t result = map(status.hold, remote);
                if (status.extensionType == WPAD_EXT_NUNCHUK || status.extensionType == WPAD_EXT_MPLUS_NUNCHUK) {
                    static const Mapping nunchuk[] = {
                            {WPAD_NUNCHUK_STICK_EMULATION_UP, GuiTrigger::STICK_L_UP},
                            {WPAD_NUNCHUK_STICK_EMULATION_DOWN, GuiTrigger::STICK_L_DOWN},
                            {WPAD_NUNCHUK_STICK_EMULATION_LEFT, GuiTrigger::STICK_L_LEFT},
                            {WPAD_NUNCHUK_STICK_EMULATION_RIGHT, GuiTrigger::STICK_L_RIGHT},
                    };
                    result |= map(status.nunchuck.hold, nunchuk);
                }
                return result;
            }
            default:
                return 0;
        }
    }

    WirelessSamples samples;
    int probedType     = -1;
    bool remote        = false;
    bool discontinuity = false;
    bool freshDevice   = false;
};
#endif
