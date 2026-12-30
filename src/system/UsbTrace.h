#pragma once

#include "BootTrace.h"
#include "game/UsbStatus.h"

// Sample only published MCP snapshots on the render thread. These stages
// describe the title list, never the electrical state or health of a drive.
class UsbTrace {
public:
    void observe(const UsbStatus &status, BootTrace::Trace &trace) {
        if (!status.scans || status.scans == lastScan) return;
        lastScan = status.scans;
        if (status.scanFailed()) {
            if (!failed) trace.mark("title-scan-failed");
            failed = true;
            return;
        }
        if (!status.latestGames) {
            if (failed || !seen || lastGames) trace.mark("usb-no-games");
        } else if (seen && status.latestGames < lastGames) {
            trace.mark("usb-count-dropped");
        } else if (failed || !lastGames) {
            trace.mark("usb-games-listed");
        }
        failed    = false;
        seen      = true;
        lastGames = status.latestGames;
    }

private:
    unsigned lastScan = 0;
    size_t lastGames  = 0;
    bool failed = false, seen = false;
};
