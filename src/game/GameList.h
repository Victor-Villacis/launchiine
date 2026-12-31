#ifndef GAME_LIST_H_
#define GAME_LIST_H_

#include "IconBytes.h"
#include "TitleId.h"
#include "UsbStatus.h"
#include <atomic>
#include <coreinit/cache.h>
#include <coreinit/mcp.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <gui/GuiImageData.h>
#include <gui/sigslot.h>
#include <map>
#include <memory>
#include <mutex>
#include <stdint.h>
#include <string>
#include <string_view>
#include <vector>

typedef struct _gameInfo {
    uint64_t titleId;
    MCPAppType appType;
    std::string name;        // short name, shown in the menu
    std::string longName;    // full name, only used for search ("The Legend of Zelda: ...")
    std::string productCode; // "WUP-P-ALZE/0001": product code / company code (GameTDB id "ALZE01")
    std::string gamePath;
    GuiImageData *imageData;
    MCPTitleListType mcpInfo; // as reported by MCP_TitleList, needed to launch homebrew
    bool discoveredLate = false;
} gameInfo;

//! MCP can abbreviate the indexed device to "usb" or "mlc". Homebrew
//! paths are virtual and must not be counted as installed games on NAND.
static inline bool isUsbLocation(uint64_t id, std::string_view path, const MCPTitleListType &record) {
    return !isHomebrewTitle(id) && (path.rfind("/vol/storage_usb", 0) == 0 || std::memcmp(record.indexedDevice, "usb", 3) == 0);
}

static inline bool isUsbTitle(const gameInfo &info) {
    return isUsbLocation(info.titleId, info.gamePath, info.mcpInfo);
}

static inline const char *storageLabel(const gameInfo &info) {
    if (isHomebrewTitle(info.titleId)) {
        return "SD";
    }
    if (isUsbTitle(info)) {
        return "USB";
    }
    return info.gamePath.rfind("/vol/storage_mlc", 0) == 0 || std::memcmp(info.mcpInfo.indexedDevice, "mlc", 3) == 0 ? "Console" : "";
}

//! Directory with iconTex.tga, bootTvTex.tga, ... For homebrew this is a virtual path the
//! plugin serves through FSOpenFile, read it with FSUtils::LoadFileRawFS.
static inline std::string metaDirectoryFor(const gameInfo *info) {
    if (isHomebrewTitle(info->titleId)) {
        char path[64];
        snprintf(path, sizeof(path), "/vol/storage_mlc01/sys/title/%08X/%08X/meta", (uint32_t) (info->titleId >> 32), (uint32_t) info->titleId);
        return path;
    }
    return info->gamePath + "/meta";
}

/**
 * Threading model:
 *  - load() runs on a worker thread. It enumerates titles and loads names/icons,
 *    but it never touches the GUI and never mutates a gameInfo that is already
 *    visible to the GUI. Instead it queues events.
 *  - pollEvents() must be called from the render thread (MainWindow::process,
 *    which runs while the GUI lock is held). It applies the queued results to the
 *    gameInfo structs and emits the signals, so every slot runs on the render thread.
 */
class GameList {
public:
    //! Render thread only. Number of titles whose initial details have been applied.
    size_t readyTitleCount() const {
        return readyCount;
    }

    // Optional observer, set before load(). Raw records include updates and DLC.
    using SnapshotObserver         = void (*)(const MCPTitleListType *, size_t);
    SnapshotObserver observeTitles = nullptr;

    //! Render thread only. First reads are covered by readyTitleCount().
    //! Track later corrections independently, even during the next USB batch.
    uint32_t readyNameRevision() const {
        return namesChanged;
    }

    GameList();

    ~GameList();

    int32_t size() {
        std::lock_guard<std::mutex> guard(listLock);
        return (int32_t) fullGameList.size();
    }

    gameInfo *getGameInfo(uint64_t titleId);

    //! Render thread only. Copy membership under lock. Titles belong to this
    //! list and stay at stable addresses until the menu is destroyed.
    std::vector<gameInfo *> snapshot() const;

    //! Read-only worker results. Never query devices from the render thread.
    UsbStatus usbStatus() const {
        std::lock_guard<std::mutex> guard(listLock);
        return usb;
    }

    //! Worker thread only. Returns early once stopLoading() was called.
    //! Details are loaded starting at the page that holds priorityTitleId, then outwards
    //! from whatever page the focus title (see setFocusTitle) is on.
    int32_t load(uint64_t priorityTitleId = 0);

    //! Ask a running load() to stop after the current title. The caller has to wait for
    //! load() to return (MainWindow keeps the future of the loader thread).
    void stopLoading() {
        stopAsyncLoading = true;
    }

    //! Pause the loader (after the current title) and the texture creation, e.g. while a
    //! title is being launched. Any thread.
    void setPaused(bool paused) {
        pausedLoading = paused;
    }

    // Render thread. Poll once per frame before live launch checks. A pause
    // request alone cannot interrupt an in-flight call. Once acknowledged,
    // the single loader stays idle until setPaused(false) or shutdown.
    bool pauseForLaunch() {
        pausedLoading = true;
        return loaderParked;
    }

    //! Render thread only.
    void pollEvents();

    // Optional render-thread scheduling. Configure once before the first scan.
    void deferIcons() { lazyIcons = true; }
    void uploadVisible(uint64_t selected, const std::vector<uint64_t> &visible);
    uint32_t uploadedIcons() const { return iconCount; }
    size_t deferredIcons() const { return waiting.size(); }

    //! The loader prefers titles close to this one (the selection), any thread.
    void setFocusTitle(uint64_t titleId) {
        std::lock_guard<std::mutex> guard(focusLock);
        focusTitle = titleId;
    }

    //! Order of the icons on screen, so the loader can work page by page
    void setDisplayOrder(const std::vector<uint64_t> &order) {
        std::lock_guard<std::mutex> guard(focusLock);
        displayOrder  = order;
        layoutChanged = true;
    }

    sigslot::signal1<GameList *> titleListChanged;
    sigslot::signal1<gameInfo *> titleUpdated;

private:
    class Loader;

    struct PendingEvent {
        enum Type {
            LIST_CHANGED,
            DETAILS_READY,
            TITLE_UPDATED,
            NAME_REFRESHED,
        } type;
        gameInfo *info          = nullptr;
        std::string name        = "";
        std::string longName    = "";
        std::string productCode = "";
        bool hasName            = false;
        //! Sanitized TGA. The texture is created from it on the render thread: creating a
        //! GuiImageData calls GX2Invalidate, which writes into the GX2 command buffer and must
        //! never run concurrently with rendering (that hung the GPU at random icons).
        //! Share the immutable bytes with the worker's cache until this event
        //! renders. The worker may replace a cache entry in the meantime.
        IconBytes iconTga{};
        size_t count = 0;
    };

    void queueEvent(PendingEvent &&event);

    std::vector<std::unique_ptr<gameInfo>> fullGameList;
    std::map<uint64_t, gameInfo *> byId;
    mutable std::mutex listLock;
    UsbStatus usb;

    std::mutex pendingLock;
    std::deque<PendingEvent> pendingEvents;

    //! render thread only: events taken from pendingEvents but not applied yet
    std::deque<PendingEvent> renderQueue;

    static constexpr unsigned MAX_TEXTURES_PER_FRAME = 3;
    unsigned uploads                                 = 0;
    bool lazyIcons = false, visibilityDirty = false;
    std::map<uint64_t, std::pair<gameInfo *, IconBytes>> waiting;
    size_t waitingBytes    = 0;
    uint64_t lastSelection = 0;
    std::vector<uint64_t> lastVisible;
    void uploadIcon(gameInfo *info, const IconBytes &icon);

    std::atomic<bool> stopAsyncLoading{false};
    // Render thread only. Count successfully decoded TGA inputs, not GPU memory.
    uint32_t iconCount    = 0;
    uint64_t iconBytes    = 0;
    size_t readyCount     = 0;
    uint32_t namesChanged = 0;
    std::atomic<bool> pausedLoading{false};
    std::atomic<bool> loaderParked{false}; // written only by the loader

    //! loader thread: wait while paused, returns false when stopped
    bool waitWhilePaused();
    bool hasDisplayOrder() {
        std::lock_guard<std::mutex> guard(focusLock);
        return !displayOrder.empty();
    }
    //! no std::atomic<uint64_t>: 64 bit atomics need libatomic on the 32 bit PowerPC
    std::mutex focusLock;
    uint64_t focusTitle = 0;
    std::vector<uint64_t> displayOrder;
    bool layoutChanged = false;
};

#endif
