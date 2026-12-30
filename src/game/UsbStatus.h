#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// Snapshot of what the OS reported during startup. A listed mount path
// leaves the readability of individual games unverified.
struct UsbStatus {
    enum class Volume {
        Unknown,
        NotListed,
        Device,
        Mount
    };
    enum class Error {
        None,
        Open,
        Count,
        List,
        InvalidCount
    };

    // Avoid heap allocation when copying the scan status each frame. An
    // empty path means no single, unambiguous volume can be queried.
    using MountPath = std::array<char, 32>;
    MountPath mountPath{};
    Volume volume            = Volume::Unknown;
    unsigned scans           = 0;
    unsigned successfulScans = 0;
    Error error              = Error::None;
    bool finished            = false;
    int64_t durationMs       = 0;  // latest MCP query, excluding icon and name reads
    int64_t elapsedMs        = 0;  // from loader start to latest query completion
    int64_t firstGameMs      = -1; // first snapshot containing a USB game

    // Keep the last successful title counts if the next MCP call fails.
    // USB games are distinct IDs across all USB records, even if a copy on
    // internal storage was picked for the grid. Updates and DLC are data only.
    bool hasUsbRecords = false;
    bool mediaError    = false; // latched independently of MCP for this loader
    size_t latestGames = 0;
    size_t seenGames   = 0;

    bool scanFailed() const {
        return error != Error::None;
    }

    bool canQuerySpace() const {
        return !mediaError && !scanFailed() && volume == Volume::Mount && mountPath[0];
    }

    std::string scanDetails() const {
        if (mediaError) return "Power off before checking USB";
        if (!scans) return "Checking USB";
        const auto duration = std::to_string(durationMs) + " ms";
        switch (error) {
            case Error::Open:
                return "MCP open failed · " + duration;
            case Error::Count:
                return "Title count failed · " + duration;
            case Error::List:
                return "Title list failed · " + duration;
            case Error::InvalidCount:
                return "Invalid title count · " + duration;
            case Error::None:
                break;
        }
        if (firstGameMs >= 0) {
            return "Scan " + duration + " · first USB game " + std::to_string(firstGameMs) + " ms";
        }
        return "Scan " + duration + " · " + std::to_string(elapsedMs / 1000) + " s elapsed";
    }

    const char *volumeLabel() const {
        switch (volume) {
            case Volume::Mount:
                return "USB mount listed";
            case Volume::Device:
                return "USB device listed";
            case Volume::NotListed:
                return "No USB device listed";
            default:
                return "USB status unknown";
        }
    }

    std::string summary() const {
        if (mediaError) return "USB media error";
        if (scans == 0) {
            return "Checking USB";
        }
        if (scanFailed()) {
            return seenGames ? "USB scan failed · " + std::to_string(seenGames) + " seen" : "USB scan failed";
        }
        if (latestGames < seenGames) {
            return "USB " + std::to_string(latestGames) + " listed · " + std::to_string(seenGames) + " seen";
        }
        if (latestGames) {
            return "USB · " + std::to_string(latestGames) + (latestGames == 1 ? " game" : " games");
        }
        if (hasUsbRecords) {
            return "USB data · 0 games";
        }
        if (volume == Volume::NotListed && !finished) {
            return "Checking USB";
        }
        return volumeLabel();
    }
};
