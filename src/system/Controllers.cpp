/*
 * Read-only controller queries adapted from libbloopair v1.1.0
 * https://github.com/GaryOderNichts/Bloopair/blob/v1.1.0/libbloopair/source/bloopair.c
 * Copyright (C) 2021-2023 GaryOderNichts
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * This program is free software, distributed without warranty. You may
 * redistribute and modify it under the GNU General Public License, version
 * 2 or any later version. See LICENSE for the full license terms.
 */
#include "ControllerLabels.h"
#include <atomic>
#ifdef __WIIU__
#include <coreinit/ios.h>
#include <coreinit/memorymap.h>
#include <padscore/wpad.h>
#include <vpad/input.h>

// Both symbols are in the pinned WUT import library, but the 2021
// header predates their declarations.
extern "C" uint8_t WPADGetBatteryLevel(WPADChan channel);
extern "C" BOOL WPADGetPowerSaveMode(WPADChan channel);
#endif
extern "C" int32_t __real_VPADRead(VPADChan, VPADStatus *, uint32_t, VPADReadError *);

namespace {
    std::atomic<int> battery{-1};
}

// Preserve the existing read exactly. A second read to check the GamePad
// battery would consume touch and button events before libgui sees them.
extern "C" int32_t __wrap_VPADRead(VPADChan chan, VPADStatus *samples, uint32_t count, VPADReadError *error) {
    int32_t result = __real_VPADRead(chan, samples, count, error);
    if (chan == VPAD_CHAN_0) {
        if (result > 0 && count && samples) battery.store(samples[0].battery, std::memory_order_relaxed);
        else if (error && *error == VPAD_READ_INVALID_CONTROLLER)
            battery.store(-1, std::memory_order_relaxed);
    }
    return result;
}

namespace Controllers {
    namespace {
        std::array<Device, 5> pads;
        std::array<bool, 4> charging{};
        std::string status = "Bloopair not checked";

        // Match libbloopair's BTRM vector sizes and alignment. Reuse the
        // buffer across channels. Only the menu thread issues queries.
        struct Message {
            alignas(128) IOSVec vectors[2];
            alignas(128) uint8_t request[4104];
            alignas(128) uint8_t response[4108];

            int32_t query(IOSHandle fd, uint8_t function, uint8_t handle = 0) {
                std::memset(request, 0, sizeof(request));
                std::memset(response, 0, sizeof(response));
                request[0]    = handle;
                request[4096] = 0x10;
                request[4097] = function;
                vectors[0]    = {request, sizeof(request), nullptr};
                vectors[1]    = {response, sizeof(response), nullptr};
                return IOS_Ioctlv(fd, 0, 1, 1, vectors);
            }
        };
        Message message;

#ifdef __WIIU__
        // libbloopair 1.1 exposes no public WPAD channel → Bluetooth handle
        // conversion. Its 5.5.x adapter reads padscore's context table left in
        // r0 by WPADGetPowerSaveMode. Never consult it without a confirmed
        // compatible IPC version, a Pro channel and mapped addresses.
        bool channelHandle(int channel, uint8_t &handle) {
            uint32_t table;
            WPADGetPowerSaveMode(WPAD_CHAN_0);
            asm volatile("or %0, 0, 0"
                         : "=r"(table)::"memory");
            if (table < 0x10000 || (table & 3) || !OSIsAddressValid(table)) return false;
            const auto base = *reinterpret_cast<const volatile uint32_t *>(table);
            if (base < 0x10000 || (base & 3) || base > UINT32_MAX - 4 * 0xc28) return false;
            const uint32_t address = base + channel * 0xc28 + 0x90b;
            if (!OSIsAddressValid(address)) return false;
            handle = *reinterpret_cast<const volatile uint8_t *>(address);
            return handle != 0xff;
        }
#endif

        class Session {
        public:
            Session() {
                fd                = IOS_Open("/dev/usb/btrm", static_cast<IOSOpenMode>(0));
                const int version = fd < 0 ? -1 : message.query(fd, 0);
                if (version <= 0 || version > 0xffffff) {
                    status = "Bloopair unavailable";
                    return;
                }
                status     = "Bloopair " + std::to_string(version >> 16) + "." + std::to_string((version >> 8) & 255) + "." + std::to_string(version & 255);
                compatible = version == 0x010100;
                if (!compatible) status += " (Wii U labels)";
            }
            ~Session() {
                if (fd >= 0) IOS_Close(fd);
            }
            Session(const Session &) = delete;
            Session &operator=(const Session &) = delete;

            void inspect(int channel, Device &device) const {
                uint8_t handle;
                if (!compatible || !channelHandle(channel, handle)) return;
                // GET_CONTROLLER_INFORMATION returns six bytes including
                // alignment. GET_CONTROLLER_MAPPING returns a *pair count*.
                if (message.query(fd, 4, handle) != 6) return;
                const auto model = static_cast<Model>(message.response[0]);
                const auto count = message.query(fd, 10, handle);
                const bool valid = count >= 0 && count <= 255;
                identify(device, model, valid ? message.response : nullptr, valid ? count : 0);
            }

        private:
            IOSHandle fd;
            bool compatible = false;
        };

        void gamePad() {
            static int previous = -2;
            auto &device        = pads[0];
            const int level     = battery.load(std::memory_order_relaxed);
            if (previous == level) return;
            previous         = level;
            device.name      = "Wii U GamePad";
            device.connected = level >= 0;
            device.battery   = level == 0 ? "Charging" : level >= 1 && level <= 6 ? "Battery " + std::to_string(level) + "/6"
                                                                                  : "Battery unknown";
        }

        void wireless(int channel, Session *session) {
            auto &device    = pads[channel + 1];
            device          = {};
            const auto chan = static_cast<WPADChan>(channel);
            WPADExtensionType type;
            if (WPADProbe(chan, &type) != 0) {
                charging[channel] = false;
                return;
            }
            if (type != WPAD_EXT_PRO_CONTROLLER) charging[channel] = false;
            // Unsupported extensions cannot send menu actions. Advertising
            // them as a Wii Remote would incorrectly satisfy a game profile.
            const bool classic = type == WPAD_EXT_CLASSIC || type == WPAD_EXT_MPLUS_CLASSIC;
            const bool nunchuk = type == WPAD_EXT_NUNCHUK || type == WPAD_EXT_MPLUS_NUNCHUK;
            if (type != WPAD_EXT_PRO_CONTROLLER && !classic && !nunchuk && type != WPAD_EXT_CORE && type != WPAD_EXT_MPLUS) return;
            device.connected = true;
            const auto level = WPADGetBatteryLevel(chan);
            device.battery   = level <= 4 ? "Battery " + std::to_string(level) + "/4" : "Battery unknown";
            if (type == WPAD_EXT_PRO_CONTROLLER) {
                if (charging[channel]) device.battery = "Charging";
                device.name = "Wii U Pro Controller";
                if (session) session->inspect(channel, device);
                else
                    Session().inspect(channel, device);
            } else if (classic) {
                device.name = "Classic Controller";
            } else {
                device.remote = true;
                device.name   = nunchuk ? "Wii Remote + Nunchuk" : "Wii Remote";
                device.labels = {"A", "B", "1", "2", "B", "-", "-", "-", "+", "-"};
            }
        }
    } // namespace

    const char *Device::shortKey(Button button) const { return compact(key(button)); }

    const Device &get(int channel) {
        static const Device missing;
        return channel >= -1 && channel <= 3 ? pads[channel + 1] : missing;
    }

    const std::string &bloopairStatus() { return status; }

    void refresh() {
        gamePad();
        Session session;
        for (int channel = 0; channel < 4; ++channel) wireless(channel, &session);
    }

    void activate(int channel) {
        if (channel == -1) gamePad();
        if (channel >= 0 && channel < 4 && !pads[channel + 1].connected) wireless(channel, nullptr);
    }

    bool gamePadDisconnected() {
        // The VPADRead wrapper clears this on an explicit invalid-controller
        // report. A transient no-samples result preserves the previous value.
        return battery.load(std::memory_order_relaxed) < 0;
    }

    void observeCharging(int channel, bool value) {
        if (channel >= 0 && channel < 4) charging[channel] = value;
    }

    void disconnect(int channel) {
        observeCharging(channel, false);
        if (channel >= 0 && channel < 4 && pads[channel + 1].connected) pads[channel + 1] = {};
    }
} // namespace Controllers
