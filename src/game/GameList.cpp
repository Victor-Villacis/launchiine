#include <algorithm>
#include <coreinit/cache.h>
#include <coreinit/mcp.h>
#include <coreinit/memexpheap.h>
#include <coreinit/memheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/userconfig.h>
#include <malloc.h>
#include <map>
#include <nn/acp/nn_acp_types.h>
#include <nn/acp/title.h>
#include <string.h>
#include <string>

#include "GameList.h"
#include "StartupScan.h"
#include "common/common.h"
#include "utils/AsyncExecutor.h"
#include "utils/TgaUtils.h"

#include "fs/FSUtils.h"
#include "utils/logger.h"

extern "C" int32_t ACPGetTitleMetaXmlByDevice(uint32_t titleIdUpper, uint32_t titleIdLower, ACPMetaXml *out, uint32_t device, uint32_t unk);

namespace {
    //! Size of the buffer handed to ACPGetTitleMetaXml. The struct in wut is smaller than
    //! what the system writes, so keep the generous size from the original code.
    constexpr uint32_t META_XML_BUFFER_SIZE = 0x4000;

    //! cafe.language: 0=ja 1=en 2=fr 3=de 4=it 5=es 6=zhs 7=ko 8=nl 9=pt 10=ru 11=zht
    int32_t getSystemLanguage() {
        static int32_t cachedLanguage = -1;
        if (cachedLanguage >= 0) {
            return cachedLanguage;
        }

        cachedLanguage = 1; // English as fallback
        int32_t handle = UCOpen();
        if (handle >= 0) {
            alignas(0x40) uint32_t language = 1;
            alignas(0x40) UCSysConfig config;
            memset(&config, 0, sizeof(config));
            strncpy(config.name, "cafe.language", sizeof(config.name) - 1);
            config.dataType = UC_DATATYPE_UNSIGNED_INT;
            config.dataSize = sizeof(language);
            config.data     = &language;
            if (UCReadSysConfig(handle, 1, &config) == 0 && language < 12) {
                cachedLanguage = (int32_t) language;
            }
            UCClose(handle);
        }
        DEBUG_FUNCTION_LINE("System language: %d", cachedLanguage);
        return cachedLanguage;
    }

    std::string fixedString(const char *str, size_t maxLen) {
        // the fields are fixed size arrays, never trust them to be terminated
        return std::string(str, strnlen(str, maxLen));
    }

    bool readTitleName(uint64_t titleId, std::string &outName, std::string &outLongName, std::string &outProductCode) {
        auto *meta = (ACPMetaXml *) memalign(0x40, META_XML_BUFFER_SIZE);
        if (!meta) {
            return false;
        }
        memset(meta, 0, META_XML_BUFFER_SIZE);

        //! the homebrew plugin only answers the ...ByDevice variant (that's what the Wii U Menu uses)
        int32_t acpResult = isHomebrewTitle(titleId)
                                    ? ACPGetTitleMetaXmlByDevice((uint32_t) (titleId >> 32), (uint32_t) titleId, meta, 0, 0)
                                    : ACPGetTitleMetaXml(titleId, meta);
        bool result       = false;
        if (acpResult >= 0) {
            const char *names[12] = {
                    meta->shortname_ja, meta->shortname_en, meta->shortname_fr,
                    meta->shortname_de, meta->shortname_it, meta->shortname_es,
                    meta->shortname_zhs, meta->shortname_ko, meta->shortname_nl,
                    meta->shortname_pt, meta->shortname_ru, meta->shortname_zht};
            const char *name = names[getSystemLanguage()];
            if (name[0] == '\0') {
                name = meta->shortname_en;
            }
            if (name[0] == '\0') {
                name = meta->shortname_ja;
            }
            if (name[0] != '\0') {
                outName = fixedString(name, sizeof(meta->shortname_en));
                result  = true;
            }

            const char *longNames[12] = {
                    meta->longname_ja, meta->longname_en, meta->longname_fr,
                    meta->longname_de, meta->longname_it, meta->longname_es,
                    meta->longname_zhs, meta->longname_ko, meta->longname_nl,
                    meta->longname_pt, meta->longname_ru, meta->longname_zht};
            const char *longName = longNames[getSystemLanguage()];
            if (longName[0] == '\0') {
                longName = meta->longname_en;
            }
            outLongName = fixedString(longName, sizeof(meta->longname_en));
            //! "WUP-P-AMKE/0001": product and company code, together they give the GameTDB id
            outProductCode      = fixedString(meta->product_code, sizeof(meta->product_code));
            std::string company = fixedString(meta->company_code, sizeof(meta->company_code));
            if (!company.empty()) {
                outProductCode += "/" + company;
            }
        }
        free(meta);
        return result;
    }

    constexpr const char *NAME_CACHE_DIR  = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *NAME_CACHE_FILE = "fs:/vol/external01/wiiu/launchiine/names.txt";

    struct CachedName {
        std::string name;
        std::string longName;
        std::string productCode;
    };

    std::string sanitizeCacheField(const std::string &in) {
        std::string out = in;
        for (auto &c : out) {
            if (c == '\t' || c == '\n' || c == '\r') {
                c = ' ';
            }
        }
        return out;
    }

    //! "TITLEID\tshort name\tlong name\n" per line
    std::map<uint64_t, CachedName> loadNameCache() {
        std::map<uint64_t, CachedName> result;
        uint8_t *buffer = nullptr;
        uint32_t size   = 0;
        if (FSUtils::LoadFileToMem(NAME_CACHE_FILE, &buffer, &size) <= 0 || buffer == nullptr) {
            return result;
        }
        std::string text((const char *) buffer, size);
        free(buffer);

        size_t lineStart = 0;
        while (lineStart < text.size()) {
            size_t lineEnd = text.find('\n', lineStart);
            if (lineEnd == std::string::npos) {
                lineEnd = text.size();
            }
            std::string line = text.substr(lineStart, lineEnd - lineStart);
            lineStart        = lineEnd + 1;

            size_t tab1 = line.find('\t');
            size_t tab2 = tab1 == std::string::npos ? std::string::npos : line.find('\t', tab1 + 1);
            if (tab2 == std::string::npos) {
                continue;
            }
            uint64_t titleId = strtoull(line.substr(0, tab1).c_str(), nullptr, 16);
            if (titleId != 0) {
                //! 4th field (product code) is optional, older caches don't have it
                size_t tab3          = line.find('\t', tab2 + 1);
                std::string longName = line.substr(tab2 + 1, tab3 == std::string::npos ? std::string::npos : tab3 - tab2 - 1);
                std::string product  = tab3 == std::string::npos ? "" : line.substr(tab3 + 1);
                result[titleId]      = {line.substr(tab1 + 1, tab2 - tab1 - 1), longName, product};
            }
        }
        DEBUG_FUNCTION_LINE("Loaded %d cached names", (int) result.size());
        return result;
    }

    void saveNameCache(const std::map<uint64_t, CachedName> &names) {
        std::string text;
        char id[20];
        for (auto &entry : names) {
            snprintf(id, sizeof(id), "%016llX", (unsigned long long) entry.first);
            text += id;
            text += '\t';
            text += sanitizeCacheField(entry.second.name);
            text += '\t';
            text += sanitizeCacheField(entry.second.longName);
            text += '\t';
            text += sanitizeCacheField(entry.second.productCode);
            text += '\n';
        }
        FSUtils::CreateSubfolder(NAME_CACHE_DIR);
        if (FSUtils::saveBufferToFile(NAME_CACHE_FILE, (void *) text.data(), text.size()) != (int32_t) text.size()) {
            DEBUG_FUNCTION_LINE("Failed to save the name cache");
        } else {
            DEBUG_FUNCTION_LINE("Saved %d names to the cache", (int) names.size());
        }
    }

    //! Icon cache: reading ~190 iconTex.tga files from MLC/USB takes 6-7 s, one file on the
    //! SD card is much faster. Per entry: title id (8 bytes), size (4 bytes), sanitized TGA.
    constexpr const char *ICON_CACHE_FILE = "fs:/vol/external01/wiiu/launchiine/icons.bin";
    constexpr uint32_t ICON_CACHE_MAGIC   = 0x4C494331; // "LIC1"

    std::map<uint64_t, std::vector<uint8_t>> loadIconCache() {
        std::map<uint64_t, std::vector<uint8_t>> result;
        uint8_t *buffer = nullptr;
        uint32_t size   = 0;
        if (FSUtils::LoadFileToMem(ICON_CACHE_FILE, &buffer, &size) <= 0 || buffer == nullptr) {
            return result;
        }
        auto read32 = [&](uint32_t pos) {
            return ((uint32_t) buffer[pos] << 24) | ((uint32_t) buffer[pos + 1] << 16) | ((uint32_t) buffer[pos + 2] << 8) | buffer[pos + 3];
        };
        if (size >= 4 && read32(0) == ICON_CACHE_MAGIC) {
            uint32_t pos = 4;
            while (pos + 12 <= size) {
                uint64_t titleId = ((uint64_t) read32(pos) << 32) | read32(pos + 4);
                uint32_t length  = read32(pos + 8);
                pos += 12;
                if (length == 0 || length > size - pos) {
                    break; // truncated file, keep what was complete
                }
                result[titleId].assign(buffer + pos, buffer + pos + length);
                pos += length;
            }
        }
        free(buffer);
        DEBUG_FUNCTION_LINE("Loaded %d cached icons", (int) result.size());
        return result;
    }

    void saveIconCache(const std::map<uint64_t, std::vector<uint8_t>> &icons) {
        std::vector<uint8_t> data;
        size_t total = 4;
        for (auto const &x : icons) {
            total += 12 + x.second.size();
        }
        data.reserve(total);
        auto put32 = [&](uint32_t v) {
            data.push_back(v >> 24);
            data.push_back(v >> 16);
            data.push_back(v >> 8);
            data.push_back(v);
        };
        put32(ICON_CACHE_MAGIC);
        for (auto const &x : icons) {
            put32((uint32_t) (x.first >> 32));
            put32((uint32_t) x.first);
            put32(x.second.size());
            data.insert(data.end(), x.second.begin(), x.second.end());
        }
        FSUtils::CreateSubfolder(NAME_CACHE_DIR);
        if (FSUtils::saveBufferToFile(ICON_CACHE_FILE, data.data(), data.size()) != (int32_t) data.size()) {
            DEBUG_FUNCTION_LINE("Failed to save the icon cache");
        } else {
            DEBUG_FUNCTION_LINE("Saved %d icons to the cache (%d KB)", (int) icons.size(), (int) (data.size() / 1024));
        }
    }

    //! Loader thread: reads and sanitizes the icon. No GX2 calls here.
    bool readTitleIcon(uint64_t titleId, const std::string &metaDir, std::vector<uint8_t> &outTga) {
        std::string iconPath = metaDir + "/iconTex.tga";
        //! Own FSClient, never the shared devoptab one: the render thread reads splash
        //! screens through devoptab at the same time. Also the only way that works for the
        //! virtual homebrew files.
        std::vector<uint8_t> raw;
        if (!FSUtils::LoadFileRawFS(iconPath.c_str(), raw) || raw.empty()) {
            DEBUG_FUNCTION_LINE("%016llX: no icon file", titleId);
            return false;
        }
        uint32_t bufferSize = raw.size();
        uint8_t *buffer     = (uint8_t *) malloc(bufferSize);
        if (!buffer) {
            return false;
        }
        memcpy(buffer, raw.data(), bufferSize);

        //! (no MEMGetTotalFreeSizeForExpHeap here: walking the heap from this thread while
        //! others allocate is not safe)
        DEBUG_FUNCTION_LINE_VERBOSE("%016llX: icon %u bytes, type %u, %ux%u, %u bpp", titleId, bufferSize,
                                    bufferSize >= 18 ? buffer[2] : 0,
                                    bufferSize >= 18 ? (buffer[12] | (buffer[13] << 8)) : 0,
                                    bufferSize >= 18 ? (buffer[14] | (buffer[15] << 8)) : 0,
                                    bufferSize >= 18 ? buffer[16] : 0);

        bool valid = sanitizeTga(buffer, bufferSize, outTga);
        free(buffer);
        if (!valid) {
            DEBUG_FUNCTION_LINE("%016llX: unsupported or broken icon, skipped", titleId);
            outTga.clear();
            return false;
        }
        return true;
    }
} // namespace

GameList::GameList() = default;

GameList::~GameList() {
    //! MainWindow has already stopped and joined the loader at this point
    stopAsyncLoading = true;

    pendingLock.lock();
    pendingEvents.clear();
    pendingLock.unlock();
    renderQueue.clear();

    clear();
}

void GameList::clear() {
    lock();
    for (auto const &x : fullGameList) {
        if (x != nullptr) {
            if (x->imageData != nullptr) {
                AsyncExecutor::pushForDelete(x->imageData);
                x->imageData = nullptr;
            }
            delete x;
        }
    }
    fullGameList.clear();
    //! Clear memory of the vector completely
    std::vector<gameInfo *>().swap(fullGameList);
    unlock();
}

gameInfo *GameList::getGameInfo(uint64_t titleId) {
    gameInfo *result = nullptr;
    lock();
    for (auto &info : fullGameList) {
        if (titleId == info->titleId) {
            result = info;
            break;
        }
    }
    unlock();
    return result;
}

bool GameList::waitWhilePaused() {
    while (pausedLoading && !stopAsyncLoading) {
        OSSleepTicks(OSMillisecondsToTicks(20));
    }
    return !stopAsyncLoading;
}

void GameList::queueEvent(PendingEvent &&event) {
    pendingLock.lock();
    pendingEvents.push_back(std::move(event));
    pendingLock.unlock();
}

void GameList::pollEvents() {
    pendingLock.lock();
    for (auto &event : pendingEvents) {
        renderQueue.push_back(std::move(event));
    }
    pendingEvents.clear();
    pendingLock.unlock();

    //! Creating a texture costs a few ms (decode + convert), limit it per frame.
    //! None while paused (a title is being launched).
    constexpr int MAX_TEXTURES_PER_FRAME = 3;
    int texturesCreated                  = pausedLoading ? MAX_TEXTURES_PER_FRAME : 0;

    while (!renderQueue.empty()) {
        PendingEvent &event = renderQueue.front();
        if (!event.iconTga.empty() && texturesCreated >= MAX_TEXTURES_PER_FRAME) {
            break; // next frame
        }

        switch (event.type) {
            case PendingEvent::DETAILS_READY:
                readyCount = event.count;
                break;
            case PendingEvent::LIST_CHANGED:
                titleListChanged(this);
                break;
            case PendingEvent::TITLE_UPDATED: {
                gameInfo *info = event.info;
                if (event.hasName) {
                    ++namesChanged;
                    info->name        = event.name;
                    info->longName    = event.longName;
                    info->productCode = event.productCode;
                }
                if (!event.iconTga.empty()) {
                    texturesCreated++;
                    if (info->imageData == nullptr) {
                        DEBUG_FUNCTION_LINE_VERBOSE("%016llX: creating texture", info->titleId);
                        auto *imageData = new GuiImageData(event.iconTga.data(), event.iconTga.size(), GX2_TEX_CLAMP_MODE_MIRROR);
                        if (imageData->getTexture() != nullptr) {
                            DEBUG_FUNCTION_LINE_VERBOSE("%016llX: texture ok", info->titleId);
                            info->imageData = imageData;
                        } else {
                            DEBUG_FUNCTION_LINE("%016llX: creating the texture failed", info->titleId);
                            delete imageData;
                        }
                    }
                }
                titleUpdated(info);
                break;
            }
        }
        renderQueue.pop_front();
    }
}

static std::vector<MCPTitleListType> readMenuTitles(GameList::SnapshotObserver observe) {
    MCPError mcp = MCP_Open();
    if (mcp < 0) {
        DEBUG_FUNCTION_LINE("MCP_Open failed");
        return {};
    }

    int32_t titleCount = MCP_TitleCount(mcp);
    if (titleCount < 0) {
        MCP_Close(mcp);
        return {};
    }

    //! MCP_TitleList instead of MCP_TitleListByAppType: the Aroma homebrew_on_menu plugin
    //! appends the homebrew titles to MCP_TitleList only. It writes them after the real
    //! titles without checking the buffer size, so leave plenty of room.
    constexpr uint32_t HOMEBREW_RESERVE = 1024;
    if (static_cast<uint32_t>(titleCount) > UINT32_MAX / sizeof(MCPTitleListType) - HOMEBREW_RESERVE) {
        MCP_Close(mcp);
        return {};
    }
    std::vector<MCPTitleListType> titles(titleCount + HOMEBREW_RESERVE);
    uint32_t realTitleCount = 0;
    MCPError err            = MCP_TitleList(mcp, &realTitleCount, titles.data(), titles.size() * sizeof(decltype(titles)::value_type));
    MCP_Close(mcp);
    if (err < 0) {
        DEBUG_FUNCTION_LINE("MCP_TitleList failed: %08X", err);
        return {};
    }

    static const std::vector<MCPAppType> menuAppTypes{
            MCP_APP_TYPE_GAME,
            MCP_APP_TYPE_GAME_WII,
            MCP_APP_TYPE_SYSTEM_APPS,
            MCP_APP_TYPE_SYSTEM_SETTINGS,
            MCP_APP_TYPE_FRIEND_LIST,
            MCP_APP_TYPE_MIIVERSE,
            MCP_APP_TYPE_ESHOP,
            MCP_APP_TYPE_BROWSER,
            MCP_APP_TYPE_DOWNLOAD_MANAGEMENT,
            MCP_APP_TYPE_ACCOUNT_APPS,
    };
    titles.resize(std::min<uint32_t>(realTitleCount, titles.size()));
    if (observe) {
        observe(titles.data(), titles.size());
    }
    titles.erase(std::remove_if(titles.begin(), titles.end(), [](const MCPTitleListType &t) {
                     // MCP records are packed. Don't bind a reference to an unaligned field.
                     const MCPAppType type = t.appType;
                     return std::find(menuAppTypes.begin(), menuAppTypes.end(), type) == menuAppTypes.end();
                 }),
                 titles.end());
    uint32_t homebrewCount = 0;
    for (auto &t : titles) {
        if (isHomebrewTitle(t.titleId)) {
            homebrewCount++;
        }
    }
    DEBUG_FUNCTION_LINE("MCP_TitleList: %u titles total, %u for the menu, %u homebrew", realTitleCount, (uint32_t) titles.size(), homebrewCount);
    return titles;
}

int32_t GameList::load(uint64_t priorityTitleId) {
    if (stopAsyncLoading) {
        return 0;
    }
    const OSTime start = OSGetTime();
    StartupScan scan;
    auto names = loadNameCache();

    // Only the loader owns these jobs and caches. Once published, gameInfo fields
    // such as name and imageData belong to the render thread.
    struct Job {
        gameInfo *info;
        uint64_t titleId;
        std::string metaDir;
        bool refreshName;
        bool refreshIcon = false;
        bool loaded      = false;
    };
    std::vector<Job> jobs;
    auto discover = [&]() {
        std::vector<gameInfo *> added;
        for (const auto &title : readMenuTitles(observeTitles)) {
            const uint64_t id = title.titleId;
            if (!scan.accept(id)) {
                continue;
            }
            auto *info     = new gameInfo{};
            info->titleId  = id;
            info->appType  = title.appType;
            info->gamePath = fixedString(title.path, sizeof(title.path));
            info->mcpInfo  = title;
            auto it        = names.find(id);
            if (it != names.end()) {
                info->name        = it->second.name;
                info->longName    = it->second.longName;
                info->productCode = it->second.productCode;
            } else {
                info->name = "<unknown>";
            }
            jobs.push_back({info, id, metaDirectoryFor(info), it != names.end()});
            added.push_back(info);
        }
        if (!added.empty()) {
            // Never replace entries: the grids and in-flight events hold pointers.
            {
                std::lock_guard<std::recursive_mutex> guard(_lock);
                fullGameList.insert(fullGameList.end(), added.begin(), added.end());
            }
            queueEvent(PendingEvent{PendingEvent::LIST_CHANGED});
            DEBUG_FUNCTION_LINE("Discovered %u new titles at %lld ms, %u on menu", (uint32_t) added.size(), OSTicksToMilliseconds(OSGetTime() - start), (uint32_t) jobs.size());
        }
    };

    constexpr int32_t ICONS_PER_PAGE = 15;
    if (getFocusTitle() == 0) {
        setFocusTitle(priorityTitleId);
    }
    discover();
    auto icons = loadIconCache();
    //! give the render thread a moment to sort the list and report the order
    for (int i = 0; i < 50 && !jobs.empty() && getDisplayOrder().empty() && !stopAsyncLoading; i++) {
        OSSleepTicks(OSMillisecondsToTicks(10));
    }

    std::map<uint64_t, int32_t> slotOf;
    std::vector<uint64_t> order;
    auto pickNextJob = [&]() -> int32_t {
        uint64_t focus = getFocusTitle();
        auto current   = getDisplayOrder();
        if (current != order) {
            order.swap(current);
            slotOf.clear();
            for (size_t i = 0; i < order.size(); i++) {
                slotOf[order[i]] = (int32_t) i;
            }
        }
        //! titles missing in the order (not sorted yet) go behind everything, in list order
        auto slotFor = [&](size_t jobIndex) {
            auto it = slotOf.find(jobs[jobIndex].titleId);
            return it != slotOf.end() ? it->second : (int32_t) (order.size() + jobIndex);
        };
        auto focusIt      = slotOf.find(focus);
        int32_t focusPage = focusIt != slotOf.end() ? focusIt->second / ICONS_PER_PAGE : 0;
        int32_t best      = -1;
        int32_t bestScore = 0;
        for (size_t i = 0; i < jobs.size(); i++) {
            if (jobs[i].loaded) {
                continue;
            }
            int32_t slot = slotFor(i);
            int32_t page = slot / ICONS_PER_PAGE;
            int32_t diff = page - focusPage;
            //! same page first, then +1, -1, +2, -2, ... and within a page left to right
            int32_t rank  = diff == 0 ? 0 : (diff > 0 ? diff * 2 - 1 : -diff * 2);
            int32_t score = rank * ICONS_PER_PAGE + (slot % ICONS_PER_PAGE);
            if (best < 0 || score < bestScore) {
                best      = (int32_t) i;
                bestScore = score;
            }
        }
        return best;
    };

    // A partial MCP snapshot must never evict names or icons from a previous
    // boot. Update cache entries only on successful reads, never display a
    // cached title that hasn't actually been returned by MCP.
    bool namesDirty  = false;
    bool iconsDirty  = false;
    auto flushCaches = [&]() {
        if (namesDirty && !stopAsyncLoading) {
            saveNameCache(names);
            namesDirty = false;
        }
        if (iconsDirty && !stopAsyncLoading) {
            saveIconCache(icons);
            iconsDirty = false;
        }
    };

    auto lookupName = [&](const Job &job, PendingEvent &event) {
        if (!readTitleName(job.titleId, event.name, event.longName, event.productCode)) {
            return;
        }
        // The on-disk format flattens line breaks in multi-line title names.
        // Compare like with like so a warm boot doesn't rewrite the cache.
        auto it = names.find(job.titleId);
        if (it != names.end() && it->second.name == sanitizeCacheField(event.name) &&
            it->second.longName == sanitizeCacheField(event.longName) && it->second.productCode == sanitizeCacheField(event.productCode)) {
            return;
        }
        names[job.titleId] = {event.name, event.longName, event.productCode};
        namesDirty         = true;
        event.hasName      = true;
    };

    // Interleave discovery with the slow ACP and icon refresh passes. On a
    // large USB library those checks alone can take more than a minute.
    size_t loaded = 0, published = 0, nextName = 0, nextIcon = 0;
    while (waitWhilePaused()) {
        if (scan.due(OSTicksToMilliseconds(OSGetTime() - start))) {
            discover();
            // MCP can list a game before its metadata is readable. Revisit
            // unfinished work on each scan, even if no new IDs were added.
            nextName = nextIcon = 0;
            continue;
        }
        if (loaded < jobs.size()) {
            // Prefer the page that is on screen, including any late arrivals.
            Job &job   = jobs[pickNextJob()];
            job.loaded = true;
            ++loaded;
            PendingEvent event{PendingEvent::TITLE_UPDATED};
            event.info = job.info;
            if (!job.refreshName) {
                lookupName(job, event);
            }
            auto icon = icons.find(job.titleId);
            if (icon != icons.end()) {
                job.refreshIcon = true;
                event.iconTga   = icon->second;
            } else if (readTitleIcon(job.titleId, job.metaDir, event.iconTga)) {
                icons[job.titleId] = event.iconTga;
                iconsDirty         = true;
            }
            if (event.hasName || !event.iconTga.empty()) {
                queueEvent(std::move(event));
            }
            continue;
        }
        if (published < loaded) {
            // This marker reaches the render thread only after all prior events,
            // even when the three-textures-per-frame limit leaves a long backlog.
            PendingEvent ready{PendingEvent::DETAILS_READY};
            ready.count = loaded;
            queueEvent(std::move(ready));
            published = loaded;
            flushCaches();
        }
        if (nextName < jobs.size()) {
            Job &job = jobs[nextName++];
            if (job.refreshName || names.count(job.titleId) == 0) {
                job.refreshName = false; // refresh an existing name only once
                PendingEvent event{PendingEvent::TITLE_UPDATED};
                event.info = job.info;
                lookupName(job, event);
                if (event.hasName) {
                    queueEvent(std::move(event));
                }
            }
            continue;
        }
        if (nextIcon < jobs.size()) {
            Job &job      = jobs[nextIcon++];
            auto previous = icons.find(job.titleId);
            if (job.refreshIcon || previous == icons.end()) {
                job.refreshIcon = false;
                std::vector<uint8_t> tga;
                if (readTitleIcon(job.titleId, job.metaDir, tga) && (previous == icons.end() || tga != previous->second)) {
                    if (previous == icons.end()) {
                        PendingEvent event{PendingEvent::TITLE_UPDATED};
                        event.info    = job.info;
                        event.iconTga = tga;
                        queueEvent(std::move(event));
                    }
                    icons[job.titleId] = std::move(tga);
                    iconsDirty         = true;
                }
            }
            continue;
        }
        flushCaches();
        if (scan.finished()) {
            break;
        }
        // Stay responsive to stopLoading() on a launch or exit.
        OSSleepTicks(OSMillisecondsToTicks(50));
    }
    DEBUG_FUNCTION_LINE("Title loader finished (%u titles, stopped=%d)", (uint32_t) jobs.size(), (int) stopAsyncLoading);
    return (int32_t) jobs.size();
}
