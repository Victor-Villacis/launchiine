#pragma once

#include <cstddef>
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

    Volume volume            = Volume::Unknown;
    unsigned scans           = 0;
    unsigned successfulScans = 0;
    bool scanFailed          = false;
    bool finished            = false;

    // Keep the last successful title counts if the next MCP call fails.
    // USB games are distinct IDs across all USB records, even if a copy on
    // internal storage was picked for the grid. Updates and DLC are data only.
    bool hasUsbRecords = false;
    size_t latestGames = 0;
    size_t seenGames   = 0;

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
        if (scans == 0) {
            return "Checking USB";
        }
        if (scanFailed) {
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
