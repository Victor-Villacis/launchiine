#include <algorithm>
#include <charconv>
#include <coreinit/cache.h>
#include <coreinit/mcp.h>
#include <coreinit/memexpheap.h>
#include <coreinit/memheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/userconfig.h>
#include <cstdlib>
#include <iterator>
#include <malloc.h>
#include <map>
#include <nn/acp/nn_acp_types.h>
#include <nn/acp/title.h>
#include <string.h>
#include <string>

#include "GameList.h"
#include "StartupScan.h"
#include "TitleLoadOrder.h"
#include "common/common.h"
#include "utils/AsyncExecutor.h"
#include "utils/TgaUtils.h"

#include "fs/FSUtils.h"
#include "utils/logger.h"

extern "C" int32_t ACPGetTitleMetaXmlByDevice(uint32_t titleIdUpper, uint32_t titleIdLower, ACPMetaXml *out, uint32_t device, uint32_t unk);

namespace TitleCache {
    struct Name {
        std::string name;
        std::string longName;
        std::string productCode;
    };
} // namespace TitleCache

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
        std::unique_ptr<ACPMetaXml, decltype(&free)> meta((ACPMetaXml *) memalign(0x40, META_XML_BUFFER_SIZE), free);
        if (!meta) {
            return false;
        }
        memset(meta.get(), 0, META_XML_BUFFER_SIZE);

        //! the homebrew plugin only answers the ...ByDevice variant (that's what the Wii U Menu uses)
        int32_t acpResult = isHomebrewTitle(titleId)
                                    ? ACPGetTitleMetaXmlByDevice((uint32_t) (titleId >> 32), (uint32_t) titleId, meta.get(), 0, 0)
                                    : ACPGetTitleMetaXml(titleId, meta.get());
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
        return result;
    }

    constexpr const char *NAME_CACHE_DIR  = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *NAME_CACHE_FILE = "fs:/vol/external01/wiiu/launchiine/names.txt";

    std::string sanitizeCacheField(const std::string &in) {
        std::string out = in;
        for (auto &c : out) {
            if (c == '\t' || c == '\n' || c == '\r') {
                c = ' ';
            }
        }
        return out;
    }

    // Bound tiny-record amplification independently of the file byte limit.
    // This limits rebuildable cache entries only, never the live MCP list.
    constexpr size_t MAX_CACHE_RECORDS = 8192;
    constexpr size_t MAX_PRODUCT       = sizeof(ACPMetaXml::product_code) + 1 + sizeof(ACPMetaXml::company_code);
    // 16 hex digits, three tabs and CRLF, plus the largest fields ACP can return.
    constexpr size_t MAX_NAME_RECORD  = 21 + sizeof(ACPMetaXml::shortname_en) + sizeof(ACPMetaXml::longname_en) + MAX_PRODUCT;
    constexpr uint32_t MAX_NAME_BYTES = MAX_NAME_RECORD * MAX_CACHE_RECORDS;

    std::map<uint64_t, TitleCache::Name> loadNameCache() {
        std::map<uint64_t, TitleCache::Name> result;
        uint8_t *buffer   = nullptr;
        uint32_t size     = 0;
        const auto loaded = FSUtils::LoadFileToMem(NAME_CACHE_FILE, &buffer, &size, MAX_NAME_BYTES);
        std::unique_ptr<uint8_t, decltype(&free)> file(buffer, free);
        if (loaded <= 0 || !file) {
            return result;
        }
        std::string_view text(reinterpret_cast<const char *>(file.get()), size);
        while (!text.empty() && result.size() < MAX_CACHE_RECORDS) {
            auto line = text.substr(0, text.find('\n'));
            text.remove_prefix(line.size());
            if (!text.empty()) text.remove_prefix(1); // newline
            if (line.size() > MAX_NAME_RECORD || line.size() < 19 || line[16] != '\t') continue;
            if (line.back() == '\r') line.remove_suffix(1);
            if (line.find_first_of("\0\r", 0, 2) != line.npos) continue;
            uint64_t id       = 0;
            const auto parsed = std::from_chars(line.data(), line.data() + 16, id, 16);
            if (!id || parsed.ec != std::errc{} || parsed.ptr != line.data() + 16) continue;

            line.remove_prefix(17);
            const auto separator = line.find('\t');
            if (separator == line.npos || !separator || separator > sizeof(ACPMetaXml::shortname_en)) continue;
            const auto name = line.substr(0, separator);
            line.remove_prefix(separator + 1);
            // Older caches have no product code.
            const auto tab     = line.find('\t');
            const auto full    = line.substr(0, tab);
            const auto product = tab == line.npos ? std::string_view{} : line.substr(tab + 1);
            if (full.size() > sizeof(ACPMetaXml::longname_en) || product.size() > MAX_PRODUCT || product.find('\t') != product.npos) continue;
            result[id] = {std::string(name), std::string(full), std::string(product)};
        }
        DEBUG_FUNCTION_LINE("Loaded %d cached names", (int) result.size());
        return result;
    }

    void saveNameCache(const std::map<uint64_t, TitleCache::Name> &names) {
        if (names.size() > MAX_CACHE_RECORDS) {
            DEBUG_FUNCTION_LINE("Too many names to cache, leaving existing file intact");
            return;
        }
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

    using IconCache = std::map<uint64_t, IconBytes>;

    // Only accept the uncompressed 32-bit layout produced by sanitizeTga.
    // A damaged SD cache must never send arbitrary bytes to libgui's decoder.
    bool validCachedIcon(const uint8_t *data, uint32_t length) {
        if (length < 18 || data[0] || data[1] || data[2] != 2 || data[16] != 32 || (data[17] & 0xC7)) {
            return false;
        }
        const uint32_t width  = data[12] | (data[13] << 8);
        const uint32_t height = data[14] | (data[15] << 8);
        return width && height && width <= 1024 && height <= 1024 && length == 18 + 4 * width * height;
    }

    // Menu tiles use 128px artwork. Oversized custom icons can otherwise
    // occupy 4 MiB each in both the queue and GPU. Sample pixel centers in
    // place before sharing a sanitized TGA. Neither axis is ever enlarged,
    // so each input pixel is at or ahead of its destination.
    uint32_t fitMenuIcon(uint8_t *data, uint32_t length) {
        constexpr uint32_t EDGE = 128;
        const uint32_t w        = data[12] | (data[13] << 8);
        const uint32_t h        = data[14] | (data[15] << 8);
        const auto longest      = std::max(w, h);
        if (longest <= EDGE) return length;
        const auto width  = std::max<uint32_t>(1, w * EDGE / longest);
        const auto height = std::max<uint32_t>(1, h * EDGE / longest);
        auto *dst         = data + 18;
        for (uint32_t y = 0; y < height; ++y) {
            const auto row = ((2 * y + 1) * h / (2 * height)) * w;
            for (uint32_t x = 0; x < width; ++x) {
                const auto column = (2 * x + 1) * w / (2 * width);
                std::memmove(dst, data + 18 + (row + column) * 4, 4);
                dst += 4;
            }
        }
        data[12] = width;
        data[14] = height;
        data[13] = data[15] = 0;
        return static_cast<uint32_t>(dst - data);
    }

    IconCache loadIconCache() {
        IconCache result;
        uint8_t *buffer   = nullptr;
        uint32_t size     = 0;
        const auto loaded = FSUtils::LoadFileToMem(ICON_CACHE_FILE, &buffer, &size);
        std::shared_ptr<uint8_t> file(buffer, std::free);
        if (loaded <= 0 || !buffer) {
            return result;
        }
        auto read32 = [&](uint32_t pos) {
            return ((uint32_t) buffer[pos] << 24) | ((uint32_t) buffer[pos + 1] << 16) | ((uint32_t) buffer[pos + 2] << 8) | buffer[pos + 3];
        };
        unsigned rejected = 0;
        if (size >= 4 && read32(0) == ICON_CACHE_MAGIC) {
            uint32_t pos = 4;
            while (pos + 12 <= size && result.size() < MAX_CACHE_RECORDS) {
                uint64_t titleId = ((uint64_t) read32(pos) << 32) | read32(pos + 4);
                uint32_t length  = read32(pos + 8);
                pos += 12;
                if (length > size - pos) {
                    ++rejected;
                    break; // truncated file, keep what was complete
                }
                if (titleId && validCachedIcon(buffer + pos, length)) {
                    result[titleId] = IconBytes(file, pos, fitMenuIcon(buffer + pos, length));
                } else {
                    ++rejected;
                }
                pos += length;
            }
        }
        DEBUG_FUNCTION_LINE("Loaded %d cached icons, rejected %u (shared %u bytes)", (int) result.size(), rejected, size);
        return result;
    }

    void saveIconCache(const IconCache &icons) {
        if (icons.size() > MAX_CACHE_RECORDS) {
            DEBUG_FUNCTION_LINE("Too many icons to cache, leaving existing file intact");
            return;
        }
        size_t total = 4;
        for (auto const &x : icons) {
            // FSUtils::LoadFileToMem rejects larger files. Preserve the last
            // usable cache and skip a large allocation that could never load.
            constexpr size_t MAX_CACHE_BYTES = 64 * 1024 * 1024;
            if (!x.second || x.second.size() > MAX_CACHE_BYTES - 12 || 12 + x.second.size() > MAX_CACHE_BYTES - total) {
                DEBUG_FUNCTION_LINE("Icon cache exceeds the 64 MiB read limit, leaving the existing file intact");
                return;
            }
            total += 12 + x.second.size();
        }
        // Avoid duplicating all encoded icons during a cold save. Allocate
        // before opening the cache. Headers and pixels may cross a boundary.
        const size_t capacity = std::min<size_t>(total, 256 * 1024);
        std::unique_ptr<uint8_t, decltype(&free)> data(static_cast<uint8_t *>(memalign(0x40, (capacity + 63) & ~size_t(63))), free);
        if (!data) {
            DEBUG_FUNCTION_LINE("Could not allocate icon cache output, leaving existing file intact");
            return;
        }
        FSUtils::CreateSubfolder(NAME_CACHE_DIR);
        const bool saved = FSUtils::saveChunks(ICON_CACHE_FILE, [&](auto writeChunk) {
            size_t used = 0;
            auto append = [&](const uint8_t *bytes, size_t length) {
                while (length) {
                    const size_t count = std::min(length, capacity - used);
                    std::memcpy(data.get() + used, bytes, count);
                    used += count;
                    length -= count;
                    bytes += count;
                    if (used == capacity) {
                        if (!writeChunk(data.get(), used)) return false;
                        used = 0;
                    }
                }
                return true;
            };
            auto put32 = [&](uint32_t v) {
                const uint8_t bytes[] = {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
                return append(bytes, sizeof(bytes));
            };
            if (!put32(ICON_CACHE_MAGIC)) return false;
            for (const auto &entry : icons) {
                const auto &icon = entry.second;
                if (!put32(entry.first >> 32) || !put32(entry.first) || !put32(icon.size()) || !append(icon.data(), icon.size())) return false;
            }
            return !used || writeChunk(data.get(), used);
        });
        if (!saved) {
            DEBUG_FUNCTION_LINE("Failed to save the icon cache");
        } else {
            DEBUG_FUNCTION_LINE("Saved %d icons to the cache (%d KB)", (int) icons.size(), (int) (total / 1024));
        }
    }

    //! Loader thread: reads and sanitizes the icon. No GX2 calls here.
    bool readTitleIcon(uint64_t titleId, const std::string &metaDir, std::vector<uint8_t> &outTga, bool *mediaFailure = nullptr) {
        std::string iconPath = metaDir + "/iconTex.tga";
        //! Own FSClient, never the shared devoptab one: the render thread reads splash
        //! screens through devoptab at the same time. Also the only way that works for the
        //! virtual homebrew files.
        std::vector<uint8_t> raw;
        if (!FSUtils::LoadFileRawFS(iconPath.c_str(), raw, mediaFailure) || raw.empty()) {
            DEBUG_FUNCTION_LINE("%016llX: no icon file", titleId);
            return false;
        }
        const uint32_t bufferSize = raw.size();
        const uint8_t *buffer     = raw.data();

        //! (no MEMGetTotalFreeSizeForExpHeap here: walking the heap from this thread while
        //! others allocate is not safe)
        DEBUG_FUNCTION_LINE_VERBOSE("%016llX: icon %u bytes, type %u, %ux%u, %u bpp", titleId, bufferSize,
                                    bufferSize >= 18 ? buffer[2] : 0,
                                    bufferSize >= 18 ? (buffer[12] | (buffer[13] << 8)) : 0,
                                    bufferSize >= 18 ? (buffer[14] | (buffer[15] << 8)) : 0,
                                    bufferSize >= 18 ? buffer[16] : 0);

        if (!sanitizeTga(buffer, bufferSize, outTga)) {
            DEBUG_FUNCTION_LINE("%016llX: unsupported or broken icon, skipped", titleId);
            outTga.clear();
            return false;
        }
        const auto size = fitMenuIcon(outTga.data(), outTga.size());
        if (size < outTga.size()) {
            // resize alone would retain a full-size vector for every title.
            std::vector<uint8_t>(outTga.begin(), outTga.begin() + size).swap(outTga);
        }
        return true;
    }
} // namespace

GameList::GameList() = default;

GameList::~GameList() {
    //! MainWindow has stopped and joined the loader. Dispose of GPU resources
    //! through the executor before the owning pointers release the entries.
    for (const auto &info : fullGameList) {
        if (info->imageData) {
            AsyncExecutor::pushForDelete(info->imageData);
        }
    }
}

std::vector<gameInfo *> GameList::snapshot() const {
    std::lock_guard<std::mutex> guard(listLock);
    std::vector<gameInfo *> result;
    result.reserve(fullGameList.size());
    for (const auto &info : fullGameList) {
        result.push_back(info.get());
    }
    return result;
}

gameInfo *GameList::getGameInfo(uint64_t titleId) {
    std::lock_guard<std::mutex> guard(listLock);
    auto it = byId.find(titleId);
    return it == byId.end() ? nullptr : it->second;
}

bool GameList::waitWhilePaused() {
    while (pausedLoading) {
        loaderParked = true;
        while (pausedLoading) {
            if (stopAsyncLoading) return false;
            OSSleepTicks(OSMillisecondsToTicks(20));
        }
        // Clear the acknowledgement BEFORE rechecking the request. With
        // sequentially consistent atomics, a rapid resume and re-pause can
        // only observe parked=true if the worker must recheck before I/O.
        loaderParked = false;
    }
    return !stopAsyncLoading;
}

void GameList::queueEvent(PendingEvent &&event) {
    std::lock_guard<std::mutex> guard(pendingLock);
    pendingEvents.push_back(std::move(event));
}

void GameList::uploadIcon(gameInfo *info, const IconBytes &icon) {
    ++uploads;
    auto *image = new GuiImageData(icon.data(), icon.size(), GX2_TEX_CLAMP_MODE_MIRROR);
    if (!image->getTexture()) {
        DEBUG_FUNCTION_LINE("%016llX: creating the texture failed", info->titleId);
        delete image;
        return;
    }
    info->imageData = image;
    ++iconCount;
    iconBytes += icon.size();
}

void GameList::uploadVisible(uint64_t selected, const std::vector<uint64_t> &visible) {
    if (!lazyIcons || pausedLoading || waiting.empty()) return;
    if (!visibilityDirty && selected == lastSelection && visible == lastVisible) return;
    lastSelection   = selected;
    lastVisible     = visible;
    visibilityDirty = false;

    // Only inspect the active viewport. Unseen artwork shares the worker's
    // validated bytes. Do not create GX2 resources on the background thread.
    auto visit = [&](uint64_t id) {
        auto entry = waiting.find(id);
        if (entry == waiting.end()) return;
        if (uploads >= MAX_TEXTURES_PER_FRAME) {
            visibilityDirty = true;
            return;
        }
        auto *info       = entry->second.first;
        const auto &icon = entry->second.second;
        uploadIcon(info, icon);
        waitingBytes -= icon.size();
        waiting.erase(entry);
        titleUpdated(info);
    };
    visit(selected);
    for (const auto id : visible) {
        visit(id);
        if (visibilityDirty) break;
    }
}

void GameList::pollEvents() {
    // Swap batches in constant time. A backlog spans frames and keeps its
    // place ahead of the worker's next batch, including readiness markers.
    if (renderQueue.empty()) {
        std::lock_guard<std::mutex> guard(pendingLock);
        renderQueue.swap(pendingEvents);
    }

    //! Creating a texture costs a few ms (decode + convert), limit it per frame.
    //! None while paused (a title is being launched).
    uploads                       = 0;
    constexpr size_t MAX_DEFERRED = 64 * 1024 * 1024;
    unsigned processed            = 0;
    while (!renderQueue.empty() && (!lazyIcons || processed++ < 48)) {
        PendingEvent &event = renderQueue.front();
        const bool defer    = lazyIcons && event.iconTga && waiting.size() < MAX_CACHE_RECORDS && event.iconTga.size() <= MAX_DEFERRED - waitingBytes;
        if (event.iconTga && (pausedLoading || (!defer && uploads >= MAX_TEXTURES_PER_FRAME))) break;

        switch (event.type) {
            case PendingEvent::DETAILS_READY:
                readyCount = event.count;
                DEBUG_FUNCTION_LINE("Details ready: %u titles, %u textures, %llu TGA bytes", (unsigned) readyCount, iconCount, (unsigned long long) iconBytes);
                break;
            case PendingEvent::LIST_CHANGED:
                titleListChanged(this);
                break;
            case PendingEvent::NAME_REFRESHED:
                ++namesChanged;
                [[fallthrough]];
            case PendingEvent::TITLE_UPDATED: {
                gameInfo *info = event.info;
                if (event.hasName) {
                    info->name        = std::move(event.name);
                    info->longName    = std::move(event.longName);
                    info->productCode = std::move(event.productCode);
                }
                if (event.iconTga && !info->imageData && !waiting.count(info->titleId)) {
                    if (defer) {
                        waitingBytes += event.iconTga.size();
                        waiting.emplace(info->titleId, std::make_pair(info, std::move(event.iconTga)));
                        visibilityDirty = true;
                        if (!event.hasName) break;
                    } else {
                        uploadIcon(info, event.iconTga);
                    }
                }
                titleUpdated(info);
                break;
            }
        }
        renderQueue.pop_front();
    }
}

namespace {
    // Query the same read-only MCP session as the title list. Never select,
    // mount or write to a drive. A device may be listed before its mount path.
    UsbStatus::Volume usbVolume(int32_t mcp, UsbStatus::MountPath &mount) {
        mount                    = {};
        using Volume             = UsbStatus::Volume;
        constexpr int CAPACITY   = 16;
        constexpr size_t BYTES   = sizeof(MCPDevice) * CAPACITY;
        constexpr size_t ALIGNED = (BYTES + 0x3F) & ~size_t(0x3F);
        std::unique_ptr<MCPDevice[], decltype(&free)> devices((MCPDevice *) memalign(0x40, ALIGNED), free);
        if (!devices) {
            return Volume::Unknown;
        }
        memset(devices.get(), 0, ALIGNED);
        int count = 0;
        if (MCP_DeviceList(mcp, &count, devices.get(), BYTES) < 0 || count <= 0 || count > CAPACITY) {
            return Volume::Unknown;
        }
        // An exactly full buffer may omit devices. Never infer absence from it.
        auto result                        = count == CAPACITY ? Volume::Unknown : Volume::NotListed;
        constexpr std::string_view usbPath = "/vol/storage_usb";
        for (int i = 0; i < count; ++i) {
            const auto &device = devices[i];
            const std::string_view path(device.path, strnlen(device.path, sizeof(device.path)));
            if (path.rfind(usbPath, 0) == 0 && path.size() > usbPath.size() && path.size() < sizeof(device.path) &&
                path.find_first_not_of("0123456789", usbPath.size()) == std::string_view::npos) {
                // A full list may omit a second mount. Report detection but
                // never attribute space to a guessed or truncated volume.
                if (count == CAPACITY || path.size() >= mount.size() || (mount[0] && path != mount.data())) {
                    mount = {};
                    return Volume::Mount;
                }
                memcpy(mount.data(), path.data(), path.size());
                result = Volume::Mount;
            } else if (result != Volume::Mount && memcmp(device.type, "usb", 3) == 0) {
                result = Volume::Device;
            }
        }
        return result;
    }

    UsbStatus::Error readSnapshot(std::vector<MCPTitleListType> &titles, UsbStatus &usb) {
        usb.volume     = UsbStatus::Volume::Unknown;
        usb.mountPath  = {};
        using Error    = UsbStatus::Error;
        const auto mcp = MCP_Open();
        if (mcp < 0) {
            DEBUG_FUNCTION_LINE("MCP_Open failed: %08X", mcp);
            return Error::Open;
        }

        struct Session {
            int32_t handle;
            ~Session() { MCP_Close(handle); }
        } session{mcp};

        usb.volume         = usbVolume(mcp, usb.mountPath);
        int32_t titleCount = MCP_TitleCount(mcp);
        if (titleCount < 0) {
            DEBUG_FUNCTION_LINE("MCP_TitleCount failed: %08X", titleCount);
            return Error::Count;
        }

        //! MCP_TitleList instead of MCP_TitleListByAppType: the Aroma homebrew_on_menu plugin
        //! appends the homebrew titles to MCP_TitleList only. It writes them after the real
        //! titles without checking the buffer size, so leave plenty of room.
        constexpr uint32_t HOMEBREW_RESERVE = 1024;
        // Reject implausible OS counts before resizing on a 32-bit console.
        // 8 MiB allows over 80,000 records, including updates and DLC.
        constexpr uint32_t MAX_BYTES = 8 * 1024 * 1024;
        if (static_cast<uint32_t>(titleCount) > MAX_BYTES / sizeof(MCPTitleListType) - HOMEBREW_RESERVE) {
            DEBUG_FUNCTION_LINE("MCP_TitleCount returned an invalid count: %d", titleCount);
            return Error::InvalidCount;
        }
        titles.resize(titleCount + HOMEBREW_RESERVE);
        uint32_t realTitleCount = 0;
        MCPError err            = MCP_TitleList(mcp, &realTitleCount, titles.data(), titles.size() * sizeof(MCPTitleListType));
        if (err < 0) {
            DEBUG_FUNCTION_LINE("MCP_TitleList failed: %08X", err);
            return Error::List;
        }

        if (realTitleCount > titles.size()) {
            DEBUG_FUNCTION_LINE("MCP_TitleList returned an invalid count");
            return Error::InvalidCount;
        }
        titles.resize(realTitleCount);
        return Error::None;
    }

    void filterMenuTitles(std::vector<MCPTitleListType> &titles, GameList::SnapshotObserver observe) {
        const uint32_t realTitleCount = titles.size();
        if (observe) {
            observe(titles.data(), titles.size());
        }

        static constexpr MCPAppType menuAppTypes[]{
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
        titles.erase(std::remove_if(titles.begin(), titles.end(), [](const MCPTitleListType &t) {
                         // MCP records are packed. Don't bind a reference to an unaligned field.
                         const MCPAppType type = t.appType;
                         return std::find(std::begin(menuAppTypes), std::end(menuAppTypes), type) == std::end(menuAppTypes);
                     }),
                     titles.end());
        uint32_t homebrewCount = 0;
        for (auto &t : titles) {
            if (isHomebrewTitle(t.titleId)) {
                homebrewCount++;
            }
        }
        DEBUG_FUNCTION_LINE("MCP_TitleList: %u titles total, %u for the menu, %u homebrew", realTitleCount, (uint32_t) titles.size(), homebrewCount);
    }
} // namespace

// One worker owns a session's scan schedule, jobs and caches. Once a title
// reaches the render thread, the worker only passes its address back in events.
class GameList::Loader {
public:
    explicit Loader(GameList &owner) : list(owner) {}

    int32_t run() {
        discover();
        if (!list.waitWhilePaused()) {
            return (int32_t) jobs.size();
        }
        icons = loadIconCache();
        // Give the render thread a moment to sort the first batch.
        for (int i = 0; i < 50 && !jobs.empty() && !list.hasDisplayOrder() && !list.stopAsyncLoading; ++i) {
            OSSleepTicks(OSMillisecondsToTicks(10));
        }

        // Reconsider scans and cancellation between slow reads. In a large USB
        // library even a single pass through all the names can take a minute.
        while (list.waitWhilePaused()) {
            if (scan.due(elapsedMs())) {
                discover();
                continue;
            }
            if (!pending.empty()) {
                loadDetails(nextJob());
                continue;
            }
            publishReady();
            if (nextName < jobs.size()) {
                refreshName(jobs[nextName++]);
                continue;
            }
            if (nextIcon < jobs.size()) {
                refreshIcon(jobs[nextIcon++]);
                continue;
            }
            flushCaches();
            if (scan.finished()) {
                break;
            }
            OSSleepTicks(OSMillisecondsToTicks(50));
        }
        DEBUG_FUNCTION_LINE("Title loader finished (%u titles, stopped=%d)", (uint32_t) jobs.size(), (int) list.stopAsyncLoading);
        return (int32_t) jobs.size();
    }

private:
    struct Job {
        gameInfo *info;
        uint64_t titleId;
        std::string metaDir;
        bool cachedName;
        bool cachedIcon  = false;
        bool deferred    = false;
        unsigned usbScan = 0; // zero for internal and homebrew jobs
    };

    // Jobs are append-only. Keep an index across vector reallocations and
    // track device-wide counts separately from the grid's original path.
    struct UsbRecord {
        unsigned listed = 0;
        size_t jobIndex = SIZE_MAX;
    };

    bool canRead(const Job &job) const {
        return !job.usbScan || (!usb.mediaError && job.usbScan == usb.scans);
    }

    // A successful title listing does not guarantee a readable volume.
    // Stop this worker's USB metadata reads until a fresh loader starts.
    bool readIcon(const Job &job, std::vector<uint8_t> &tga) {
        bool mediaFailure = false;
        if (readTitleIcon(job.titleId, job.metaDir, tga, &mediaFailure)) return true;
        if (job.usbScan && mediaFailure) {
            usb.mediaError = true;
            {
                std::lock_guard<std::mutex> guard(list.listLock);
                list.usb.mediaError = true;
            }
            DEBUG_FUNCTION_LINE("USB media error, skipping background USB metadata for this session");
        }
        return false;
    }

    int64_t elapsedMs() const {
        return OSTicksToMilliseconds(OSGetTime() - start);
    }

    // Count each USB game ID once per snapshot, including USB copies of
    // internal titles. The grid independently retains the first record per ID.
    std::vector<MCPTitleListType> scanTitles() {
        ++usb.scans;
        usb.finished = scan.finished();
        std::vector<MCPTitleListType> titles;
        const auto before = OSGetTime();
        usb.error         = readSnapshot(titles, usb);
        const auto after  = OSGetTime();
        usb.durationMs    = OSTicksToMilliseconds(after - before);
        usb.elapsedMs     = OSTicksToMilliseconds(after - start);
        if (usb.scanFailed()) {
            return {};
        }

        ++usb.successfulScans;
        usb.latestGames   = 0;
        usb.hasUsbRecords = false;
        for (const auto &title : titles) {
            const uint64_t id = title.titleId;
            if (!id || !isUsbLocation(id, std::string_view(title.path, sizeof(title.path)), title)) {
                continue;
            }
            usb.hasUsbRecords = true;
            if (title.appType == MCP_APP_TYPE_GAME_UPDATE || title.appType == MCP_APP_TYPE_GAME_DLC) {
                continue;
            }
            auto &last = lastUsbScan[id];
            if (isCatalogTitleId(id) && last.listed != usb.scans) {
                if (!last.listed) ++usb.seenGames;
                ++usb.latestGames;
                last.listed = usb.scans;
            }
            if (last.jobIndex < jobs.size()) {
                auto &job = jobs[last.jobIndex];
                if (job.info->gamePath == std::string_view(title.path, strnlen(title.path, sizeof(title.path)))) {
                    job.usbScan = usb.scans;
                    if (job.deferred && !usb.mediaError) {
                        pending.append(last.jobIndex, id);
                        job.deferred = false;
                    }
                }
            }
        }
        if (usb.latestGames && usb.firstGameMs < 0) {
            usb.firstGameMs = usb.elapsedMs;
        }
        filterMenuTitles(titles, list.observeTitles);
        return titles;
    }

    void discover() {
        // MCP can list games before their metadata becomes readable. Revisit
        // unfinished reads on every scan, even when no new IDs were added.
        nextName = nextIcon = 0;
        std::vector<std::unique_ptr<gameInfo>> added;
        std::map<uint64_t, gameInfo *> newIds;
        for (const auto &title : scanTitles()) {
            const uint64_t id = title.titleId;
            // Only this worker publishes new IDs. All other threads are readers.
            // Preserve the first path even if later snapshots change devices.
            if (!id || list.byId.count(id) || newIds.count(id)) {
                continue;
            }
            auto info            = std::make_unique<gameInfo>();
            info->titleId        = id;
            info->appType        = title.appType;
            info->gamePath       = fixedString(title.path, sizeof(title.path));
            info->mcpInfo        = title;
            info->discoveredLate = usb.successfulScans > 1;
            auto it              = names.find(id);
            if (it != names.end()) {
                info->name        = it->second.name;
                info->longName    = it->second.longName;
                info->productCode = it->second.productCode;
            } else {
                info->name = "<unknown>";
            }
            pending.append(jobs.size(), id);
            jobs.push_back({info.get(), id, metaDirectoryFor(info.get()), it != names.end()});
            if (isUsbTitle(*info)) {
                lastUsbScan[id].jobIndex = jobs.size() - 1;
                jobs.back().usbScan      = usb.scans;
            }
            newIds.emplace(id, info.get());
            added.push_back(std::move(info));
        }
        DEBUG_FUNCTION_LINE("Scan %u at %lld ms: %lld ms, USB %u listed/%u seen, %u new menu entries, failed=%d",
                            usb.scans, (long long) usb.elapsedMs, (long long) usb.durationMs,
                            (uint32_t) usb.latestGames, (uint32_t) usb.seenGames, (uint32_t) added.size(), (int) usb.scanFailed());
        {
            std::lock_guard<std::mutex> guard(list.listLock);
            list.usb = usb;
            if (added.empty()) {
                return;
            }
            list.byId.merge(newIds);
            list.fullGameList.insert(list.fullGameList.end(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
        }
        list.queueEvent(PendingEvent{PendingEvent::LIST_CHANGED});
        DEBUG_FUNCTION_LINE("Discovered %u new titles at %lld ms, %u on menu", (uint32_t) added.size(), elapsedMs(), (uint32_t) jobs.size());
    }

    Job &nextJob() {
        uint64_t focus;
        bool changed;
        std::vector<uint64_t> layout;
        {
            std::lock_guard<std::mutex> guard(list.focusLock);
            focus   = list.focusTitle;
            changed = list.layoutChanged;
            if (changed) {
                layout             = list.displayOrder;
                list.layoutChanged = false;
            }
        }
        if (changed) {
            pending.setLayout(layout);
        }
        return jobs[pending.take(focus)];
    }

    void loadDetails(Job &job) {
        PendingEvent event{PendingEvent::TITLE_UPDATED};
        event.info = job.info;
        // A newer scan can fail or omit this title while the queue drains.
        // Still publish cached art. A later matching scan retries missing data.
        const auto icon = icons.find(job.titleId);
        if (!canRead(job)) {
            job.deferred = !usb.mediaError && (!job.cachedName || icon == icons.end());
        } else if (!job.cachedName) {
            lookupName(job, event);
        }
        if (icon != icons.end()) {
            if (!job.cachedIcon) event.iconTga = icon->second;
            job.cachedIcon = true;
        } else if (canRead(job)) {
            std::vector<uint8_t> tga;
            if (readIcon(job, tga)) {
                event.iconTga      = IconBytes(std::move(tga));
                icons[job.titleId] = event.iconTga;
                iconsDirty         = true;
            }
        }
        if (event.hasName || event.iconTga) {
            list.queueEvent(std::move(event));
        }
    }

    void publishReady() {
        // Consumers index a contiguous prefix. Do not declare missing details
        // ready ahead of their retry. When no retry remains, use placeholders
        // for absent entries so they cannot block the rest of the library.
        const auto before = published;
        while (published < jobs.size() && (!jobs[published].deferred || scan.finished() || usb.mediaError)) ++published;
        if (published == before) return;
        // The marker follows the batch's update events even when the texture
        // limit leaves a backlog spanning many render frames.
        PendingEvent ready{PendingEvent::DETAILS_READY};
        ready.count = published;
        list.queueEvent(std::move(ready));
        flushCaches();
    }

    void lookupName(const Job &job, PendingEvent &event) {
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
    }

    void refreshName(Job &job) {
        if (!canRead(job) || (!job.cachedName && names.count(job.titleId))) {
            return;
        }
        job.cachedName = false;
        PendingEvent event{PendingEvent::NAME_REFRESHED};
        event.info = job.info;
        lookupName(job, event);
        if (event.hasName) {
            list.queueEvent(std::move(event));
        }
    }

    void refreshIcon(Job &job) {
        if (!canRead(job)) return;
        auto previous = icons.find(job.titleId);
        if (!job.cachedIcon && previous != icons.end()) {
            return;
        }
        job.cachedIcon = false;
        std::vector<uint8_t> tga;
        if (!readIcon(job, tga) || (previous != icons.end() && previous->second.matches(tga))) {
            return;
        }
        auto icon = IconBytes(std::move(tga));
        if (previous == icons.end()) {
            PendingEvent event{PendingEvent::TITLE_UPDATED};
            event.info    = job.info;
            event.iconTga = icon;
            list.queueEvent(std::move(event));
        }
        icons[job.titleId] = std::move(icon);
        iconsDirty         = true;
    }

    // A partial MCP snapshot must never evict names or icons from a previous
    // boot. Update the existing caches only after successful reads.
    void flushCaches() {
        if (namesDirty && !list.stopAsyncLoading) {
            saveNameCache(names);
            namesDirty = false;
        }
        if (iconsDirty && !list.stopAsyncLoading) {
            saveIconCache(icons);
            iconsDirty = false;
        }
    }

    GameList &list;
    const OSTime start = OSGetTime();
    StartupScan scan;
    UsbStatus usb;
    std::map<uint64_t, UsbRecord> lastUsbScan;
    TitleLoadOrder pending;
    std::vector<Job> jobs;
    size_t published = 0, nextName = 0, nextIcon = 0;
    std::map<uint64_t, TitleCache::Name> names = loadNameCache();
    IconCache icons;
    bool namesDirty = false, iconsDirty = false;
};

int32_t GameList::load(uint64_t priorityTitleId) {
    if (!waitWhilePaused()) {
        loaderParked = true;
        return 0;
    }
    {
        std::lock_guard<std::mutex> guard(focusLock);
        if (focusTitle == 0) {
            focusTitle = priorityTitleId;
        }
    }
    const auto count = Loader(*this).run();
    loaderParked     = true;
    return count;
}
