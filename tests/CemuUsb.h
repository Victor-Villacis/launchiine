#pragma once

// Linked only into cemu-usb.rpx. Keep real Cemu metadata and icon paths.
// Filter the emulator's synthetic MCP results before the loader sees them.
#include <coreinit/mcp.h>
#include <cstring>

namespace CemuUsb {
    constexpr uint64_t MENU     = 0x00050000FB000001ULL;
    constexpr uint64_t FIRST    = 0x00050000FA000001ULL;
    constexpr unsigned INTERNAL = 7;
    constexpr unsigned EXPORT   = 181;
    constexpr unsigned LARGE    = 317;
    // Both MCP calls are made by the single title worker.
    unsigned scan = 0;
} // namespace CemuUsb

extern "C" MCPError __real_MCP_DeviceList(int, int *, MCPDevice *, uint32_t);
extern "C" MCPError __wrap_MCP_DeviceList(int handle, int *count, MCPDevice *devices, uint32_t bytes) {
    using namespace CemuUsb;
    const auto result = __real_MCP_DeviceList(handle, count, devices, bytes);
    if (OSGetTitleID() != MENU || result < 0 || !count || *count < 0 || !devices || (unsigned) *count >= bytes / sizeof(MCPDevice)) return result;
    ++scan;
    if (scan > 1) {
        auto &device = devices[(*count)++];
        std::memset(&device, 0, sizeof(device));
        std::memcpy(device.type, "usb", 3);
        if (scan != 2 && scan != 4) {
            constexpr char mount[] = "/vol/storage_usb01";
            static_assert(sizeof(mount) <= sizeof(device.path));
            std::memcpy(device.path, mount, sizeof(mount));
        }
    }
    return result;
}

extern "C" MCPError __real_MCP_TitleList(int32_t, uint32_t *, MCPTitleListType *, uint32_t);
extern "C" MCPError __wrap_MCP_TitleList(int32_t handle, uint32_t *count, MCPTitleListType *titles, uint32_t bytes) {
    using namespace CemuUsb;
    const auto result = __real_MCP_TitleList(handle, count, titles, bytes);
    if (result < 0 || OSGetTitleID() != MENU || !count || !titles || !scan ||
        (*count != EXPORT + 1 && *count != LARGE + 1) || *count >= bytes / sizeof(MCPTitleListType)) {
        DEBUG_FUNCTION_LINE("USB simulation FAIL unexpected profile");
        return result;
    }
    bool present[LARGE]{}, wrapper = false;
    const unsigned total = *count - 1;
    for (unsigned i = 0; i < *count; ++i) {
        const uint64_t id = titles[i].titleId;
        if (id == MENU && !wrapper) {
            wrapper = true;
        } else if (id >= FIRST && id - FIRST < total && !present[id - FIRST]) {
            present[id - FIRST] = true;
        } else {
            DEBUG_FUNCTION_LINE("USB simulation FAIL non-fixture ID");
            return result;
        }
    }

    // Device appears before its games. A later incomplete snapshot loses
    // every external title. Reappearance must preserve the original objects.
    const unsigned limit = scan < 3 || scan == 4 ? INTERNAL : scan == 3 ? EXPORT
                                                                        : total;
    unsigned used        = 0;
    MCPTitleListType duplicate{};
    for (unsigned i = 0; i < *count; ++i) {
        const uint64_t id = titles[i].titleId;
        if (id != MENU && id >= FIRST + limit) continue;
        auto &item = titles[used++];
        if (&item != titles + i) item = titles[i];
        if (id != MENU && id >= FIRST + INTERNAL) {
            std::memset(item.indexedDevice, 0, sizeof(item.indexedDevice));
            std::memcpy(item.indexedDevice, "usb", 3);
            if (id == FIRST + INTERNAL) duplicate = item;
        }
    }
    if (limit > INTERNAL) titles[used++] = duplicate;
    *count = used;
    DEBUG_FUNCTION_LINE("USB simulation scan=%u available=%u total=%u", scan, limit, total);
    return result;
}

class CemuStress {
public:
    void step(MainWindow &window) {
        using namespace CemuUsb;
        if (finished) return;
        if (probeStarted) {
            if (window.usbLaunch.pending() && ++waited < 300) return;
            finished = true;
            if (!probeReady || window.launchInProgress || window.usbLaunch.pending()) {
                DEBUG_FUNCTION_LINE("USB simulation FAIL pause acknowledgement");
                return;
            }
            DEBUG_FUNCTION_LINE("USB simulation PASS internal=%u external=%u focus=%u", INTERNAL, probeSize - INTERNAL, probeSize);
            return;
        }
        auto &list        = window.gameList;
        const auto status = list.usbStatus();
        if (status.scans < 5) return;
        const auto total = static_cast<unsigned>(list.size());
        if (total != status.seenGames + INTERNAL || list.readyTitleCount() != total) return;
        if (status.latestGames != status.seenGames || status.volume != UsbStatus::Volume::Mount) return;
        auto &grid        = *window.libraryGrid;
        const auto last   = FIRST + total - 1;
        const auto *entry = list.getGameInfo(last);
        if (grid.getSelectedGame() != last || !entry || !entry->discoveredLate) {
            DEBUG_FUNCTION_LINE("USB simulation FAIL delayed startup focus");
            finished = true;
            return;
        }
        DEBUG_FUNCTION_LINE("USB startup focus restored before navigation");
        window.applySearch("@console");
        const auto internal = grid.resultCount();
        window.applySearch("@usb");
        const auto external = grid.resultCount();
        window.applySearch("@usb Fixture " + std::to_string(total));
        const bool narrowed = grid.resultCount() == 1 && grid.getSelectedGame() == last;
        window.applySearch("");
        window.jumpToId(last);
        finished = true;
        if ((total != EXPORT && total != LARGE) || internal != INTERNAL || external != total - INTERNAL ||
            !narrowed || grid.resultCount() != total || grid.getSelectedGame() != last || status.firstGameMs < 0) {
            DEBUG_FUNCTION_LINE("USB simulation FAIL selection internal=%u external=%u narrowed=%u", (unsigned) internal, (unsigned) external, (unsigned) narrowed);
            return;
        }
        // Use the real pause path but never inspect or launch a fixture.
        finished = false;
        probeStarted = true;
        probeSize = total;
        window.withTitleAccess(last, [this, &window] {
            probeReady = !window.launchInProgress && !window.usbLaunch.pending() && window.gameList.pauseForLaunch();
            window.gameList.setPaused(false);
        });
    }

private:
    bool finished = false, probeStarted = false, probeReady = false;
    unsigned probeSize = 0, waited = 0;
};
