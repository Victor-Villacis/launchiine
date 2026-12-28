#pragma once

#include <coreinit/mcp.h>
#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * Game update notice.
 *
 * The Wii U Menu asks Nintendo's version list server ("tagaya") which update version is the
 * latest one for every title and compares that with the update that is installed. launchiine
 * does the same on a worker thread:
 *  - the installed update versions come from MCP_TitleList (0005000E titles),
 *  - the latest versions are cached on the SD card, so the notice is there right after boot,
 *  - the version list is downloaded again at most every few hours.
 *
 * Nothing is installed here, it only tells which titles have an update.
 */
namespace Updates {
    // Cached met the six-hour limit at startup. OfflineCached means that the
    // latest attempt failed but a previous list is still available.
    enum class Status { Idle,
                        Checking,
                        Cached,
                        Online,
                        OfflineCached,
                        Failed };

    struct Entry {
        uint64_t titleId;   // 00050000 game ID, not its 0005000E update ID
        uint16_t installed; // highest separate patch version seen, zero if absent
        uint16_t latest;
    };

    struct Snapshot {
        Status status     = Status::Idle;
        int64_t checkedAt = 0; // last successful check, zero if unknown
        std::vector<Entry> available;
    };

    //! Starts a session. Repeated calls do nothing until stop().
    void start();

    //! Bypass the cache age limit. False if already checking or stopped.
    bool refresh();

    //! Consistent copy of status and available game patches, ordered by game ID.
    Snapshot snapshot();

    //! Feed each successful MCP snapshot before filtering out update titles.
    //! Accepts observations before start(), including update records seen first.
    void observe(const MCPTitleListType *records, size_t count);

    //! Asks the worker to stop and waits for it (before launching a title / exiting).
    void stop();

    //! true if a newer update than the installed one exists for this game. Any thread.
    bool hasUpdate(uint64_t titleId);

    //! Changes when status, versions or available titles change. Any thread.
    uint32_t generation();
} // namespace Updates
