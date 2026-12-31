#pragma once

#include "BootTrace.h"
#include "game/UsbStatus.h"

// Sample the loader on the render thread. An icon read can fail between
// MCP scans, including after the last successful title listing.
class UsbTrace {
public:
    void observe(const UsbStatus &status, BootTrace::Trace &trace) {
        if (status.mediaError && !reportedMediaError) {
            reportedMediaError = true;
            trace.mark("usb-media-error");
        }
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
    bool reportedMediaError = false;
    unsigned lastScan       = 0;
    size_t lastGames        = 0;
    bool failed = false, seen = false;
};
