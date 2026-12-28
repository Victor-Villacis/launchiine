#pragma once

#include "game/UsbStatus.h"
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#ifdef __WIIU__
#include <coreinit/filesystem.h>
#include <coreinit/time.h>
#include <malloc.h>
#include <nn/ac.h>
#endif

// Snapshot on request only. No timer, file creation, volume mounting or
// attempts to connect. Existing title and cover workers keep their own clients.
namespace DashboardStatus {
    inline std::string clock() {
        OSCalendarTime now{};
        OSTicksToCalendarTime(OSGetTime(), &now);
        if (now.tm_hour < 0 || now.tm_hour > 23 || now.tm_min < 0 || now.tm_min > 59) return "--:--";
        const auto two = [](int value) { return (value < 10 ? "0" : "") + std::to_string(value); };
        return two(now.tm_hour) + ":" + two(now.tm_min);
    }

    inline const char *network() {
        if (NNResult_IsFailure(ACInitialize())) return "Network unknown";
        BOOL connected    = false;
        const auto result = ACIsApplicationConnected(&connected);
        ACFinalize();
        if (NNResult_IsFailure(result)) return "Network unknown";
        return connected ? "Network connected" : "Network offline";
    }

    struct Space {
        std::optional<uint64_t> console, usb, sd;
    };

    // WUT takes a mutable path. Only pass private buffers and the unique
    // USB mount reported by the current successful scan.
    inline Space freeSpace(const UsbStatus &status) {
        auto *client = static_cast<FSClient *>(memalign(0x40, sizeof(FSClient)));
        auto *block  = static_cast<FSCmdBlock *>(memalign(0x40, sizeof(FSCmdBlock)));
        Space space;
        if (client && block) {
            FSInit();
            if (FSAddClient(client, FS_ERROR_FLAG_ALL) == FS_STATUS_OK) {
                auto read = [client, block](char *path) -> std::optional<uint64_t> {
                    FSInitCmdBlock(block);
                    uint64_t bytes = 0;
                    if (FSGetFreeSpaceSize(client, block, path, &bytes, FS_ERROR_FLAG_ALL) != FS_STATUS_OK || bytes == UINT64_MAX) return {};
                    return bytes;
                };
                char console[] = "/vol/storage_mlc01", sd[] = "/vol/external01";
                space.console = read(console);
                space.sd      = read(sd);
                if (!status.scanFailed() && status.volume == UsbStatus::Volume::Mount && status.mountPath[0]) {
                    auto path = status.mountPath;
                    space.usb = read(path.data());
                }
                FSDelClient(client, FS_ERROR_FLAG_ALL);
            }
        }
        free(block);
        free(client);
        return space;
    }

    inline std::string format(const std::optional<uint64_t> &bytes) {
        if (!bytes) return "unknown";
        constexpr uint64_t GIB = 1ULL << 30;
        if (*bytes && *bytes < GIB / 10 + 1) return "<0.1 GiB";
        return std::to_string(*bytes / GIB) + "." + std::to_string(*bytes % GIB * 10 / GIB) + " GiB";
    }
} // namespace DashboardStatus
