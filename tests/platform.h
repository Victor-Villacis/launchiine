// Small host stand-ins for the Wii U APIs used by GameList.cpp. No hardware or disk I/O.
#pragma once
#include "usb_platform.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
using OSTime   = int64_t;
using MCPError = int32_t;
using Bytes    = std::vector<uint8_t>;
using Cache    = std::map<std::string, Bytes>;
enum MCPAppType : uint32_t {
    MCP_APP_TYPE_GAME     = 0x80000000,
    MCP_APP_TYPE_GAME_WII = 0x8000002E,
    MCP_APP_TYPE_SYSTEM_APPS,
    MCP_APP_TYPE_SYSTEM_SETTINGS,
    MCP_APP_TYPE_FRIEND_LIST,
    MCP_APP_TYPE_MIIVERSE,
    MCP_APP_TYPE_ESHOP,
    MCP_APP_TYPE_BROWSER,
    MCP_APP_TYPE_DOWNLOAD_MANAGEMENT,
    MCP_APP_TYPE_ACCOUNT_APPS,
    MCP_APP_TYPE_GAME_UPDATE,
    MCP_APP_TYPE_GAME_DLC
};
struct __attribute__((packed)) MCPTitleListType {
    uint64_t titleId;
    uint32_t groupId;
    char path[56];
    MCPAppType appType;
    uint16_t titleVersion;
    uint64_t osVersion;
    uint32_t sdkVersion;
    char indexedDevice[10];
    uint8_t unk0x60;
};
static_assert(sizeof(MCPTitleListType) == 0x61);
#define LANG(x) char shortname_##x[64], longname_##x[128]
struct ACPMetaXml {
    uint64_t title_id;
    uint32_t drc_use, reserved_flag2, reserved_flag6;
    LANG(ja);
    LANG(en);
    LANG(fr);
    LANG(de);
    LANG(it);
    LANG(es);
    LANG(zhs);
    LANG(ko);
    LANG(nl);
    LANG(pt);
    LANG(ru);
    LANG(zht);
    char product_code[32], company_code[8];
};
#undef LANG
struct UCSysConfig {
    char name[32];
    uint32_t dataType, dataSize;
    void *data;
};
inline int UCOpen() { return -1; }
inline void UCClose(int) {}
inline int UCReadSysConfig(int, int, UCSysConfig *) { return -1; }
constexpr int UC_DATATYPE_UNSIGNED_INT  = 0;
constexpr int GX2_TEX_CLAMP_MODE_MIRROR = 0;
inline void *memalign(size_t align, size_t n) {
    void *out = nullptr;
    return posix_memalign(&out, align, n) == 0 ? out : nullptr;
}
template<class... A>
void simlog(const char *s, A... args) {
    if (std::getenv("SIM_VERBOSE")) {
        if constexpr (sizeof...(args)) std::fprintf(stderr, s, args...);
        else
            std::fputs(s, stderr);
        std::fputc('\n', stderr);
    }
}
#define DEBUG_FUNCTION_LINE(...)         simlog(__VA_ARGS__)
#define DEBUG_FUNCTION_LINE_VERBOSE(...) ((void) 0)
struct GuiImageData {
    inline static int live = 0;
    GuiImageData(const uint8_t *p, size_t n, int) {
        assert(p && n >= 22);
        ++live;
    }
    ~GuiImageData() { --live; }
    void *getTexture() { return this; }
};
namespace AsyncExecutor {
    template<class T>
    void pushForDelete(T *x) { delete x; }
} // namespace AsyncExecutor
namespace sigslot {
    template<class T>
    struct signal1 {
        std::function<void(T)> fn;
        void operator()(T p) {
            if (fn) fn(p);
        }
    };
} // namespace sigslot
struct Scenario {
    int menu, raw, hb;
    bool duplicate = false;
};
namespace sim {
    inline Cache files;
    inline Bytes customIcon;
    enum class IconFault { None, Missing, Malformed, Media };
    inline std::function<IconFault(const char *)> iconFault;
    inline const char *usbDevice = "usb01";
    inline int64_t ms = 0;
    inline std::function<Scenario()> active;
    inline std::function<void()> step;
    inline std::function<void(ACPMetaXml &)> customizeMetadata;
    inline std::vector<std::pair<int64_t, Scenario>> scanLog;
    inline std::vector<std::pair<std::string, size_t>> writes;
    inline int64_t filesAvailableAt = 0;
    inline int opens = 0, counts = 0, lists = 0, acps = 0, icons = 0;
    inline int badOpen = 0, badCount = 0, badList = 0;
    inline std::string gameName(uint64_t id) { return "Title " + std::to_string(id); }
    inline void advance(int64_t dt) {
        assert(dt >= 0);
        ms += dt;
        if (ms > 600000 || counts > 2000) throw std::runtime_error("loader never quiesced");
        if (step) step();
    }
    inline uint64_t gameId(int ordinal) { return 0x0005000010000000ULL + ordinal; }
    inline uint64_t hbId(int ordinal) { return 0x0005000F00000000ULL + ordinal; }
} // namespace sim
inline OSTime OSGetTime() { return sim::ms; }
inline OSTime OSMillisecondsToTicks(OSTime x) { return x; }
inline OSTime OSSecondsToTicks(OSTime x) { return 1000 * x; }
inline OSTime OSTicksToMilliseconds(OSTime x) { return x; }
inline OSTime OSTicksToSeconds(OSTime x) { return x / 1000; }
inline void OSSleepTicks(OSTime dt) { sim::advance(dt); }
inline int MCP_Open() {
    if (sim::badOpen > 0) {
        --sim::badOpen;
        sim::advance(1);
        return -3;
    }
    sim::opens++;
    return 5;
}
inline int MCP_Close(int handle) {
    assert(handle == 5);
    --sim::opens;
    assert(sim::opens >= 0);
    return 0;
}
inline int MCP_TitleCount(int handle) {
    assert(handle == 5);
    ++sim::counts;
    sim::advance(1);
    if (sim::badCount > 0) {
        --sim::badCount;
        return -4;
    }
    auto s = sim::active();
    return s.raw - s.hb; // Homebrew injected after enumeration.
}
inline int MCP_TitleList(int handle, uint32_t *out, MCPTitleListType *titles, uint32_t size) {
    assert(handle == 5);
    ++sim::lists;
    sim::advance(1);
    if (sim::badList > 0) {
        --sim::badList;
        return -5;
    }
    auto s = sim::active();
    int n  = s.menu - s.hb;
    assert(n >= 0 && s.raw >= s.menu + (s.duplicate ? 1 : 0));
    assert(size >= size_t(s.raw) * sizeof(MCPTitleListType));
    int pos  = 0;
    auto put = [&](uint64_t id, MCPAppType type, bool usb) {
        auto &t            = titles[pos++];
        t                  = {};
        t.titleId          = id;
        t.appType          = type;
        const char *device = usb ? sim::usbDevice : "mlc01";
        std::snprintf(t.indexedDevice, sizeof(t.indexedDevice), "%s", device);
        std::snprintf(t.path, sizeof(t.path), "/vol/storage_%s/usr/title/%08x/%08x", device, (unsigned) (id >> 32), (unsigned) id);
    };
    for (int i = 0; i < n; ++i) put(sim::gameId(i), i % 13 ? MCP_APP_TYPE_GAME : MCP_APP_TYPE_GAME_WII, i >= 7);
    if (s.duplicate) put(sim::gameId(2), MCP_APP_TYPE_GAME, true);
    while (pos < s.raw - s.hb) {
        if (pos % 2) put(0x0005000e10000000ULL + pos, MCP_APP_TYPE_GAME_UPDATE, true);
        else
            put(0x0005000c10000000ULL + pos, MCP_APP_TYPE_GAME_DLC, true);
    }
    for (int i = 0; i < s.hb; ++i) put(sim::hbId(i), MCP_APP_TYPE_GAME, false);
    *out = pos;
    sim::scanLog.emplace_back(sim::ms, s);
    return 0;
}
inline int ACPGetTitleMetaXml(uint64_t id, ACPMetaXml *meta) {
    ++sim::acps;
    sim::advance(130);
    if (sim::ms < sim::filesAvailableAt) return -1;
    meta->title_id = id;
    if (sim::customizeMetadata) sim::customizeMetadata(*meta);
    std::snprintf(meta->shortname_en, sizeof(meta->shortname_en), "%s", sim::gameName(id).c_str());
    std::snprintf(meta->longname_en, sizeof(meta->longname_en), "Long\n%s", sim::gameName(id).c_str());
    std::strcpy(meta->product_code, "WUP-P-GAME");
    std::strcpy(meta->company_code, "00");
    return 0;
}
extern "C" inline int32_t ACPGetTitleMetaXmlByDevice(uint32_t h, uint32_t l, ACPMetaXml *m, uint32_t, uint32_t) {
    return ACPGetTitleMetaXml((uint64_t(h) << 32) | l, m);
}
inline bool sanitizeTga(const uint8_t *p, uint32_t n, Bytes &out) {
    if (n < 18) return false; // truncated TGA header
    out.assign(p, p + n);
    return true;
}
namespace FSUtils {
    inline int LoadFileToMem(const char *path, uint8_t **out, uint32_t *n, uint32_t maxBytes = 64 * 1024 * 1024) {
        auto it = sim::files.find(path);
        if (it == sim::files.end() || it->second.empty() || it->second.size() > maxBytes) return -1;
        auto &v = it->second;
        *n      = uint32_t(v.size());
        *out    = (uint8_t *) std::malloc(*n);
        if (*n) std::memcpy(*out, v.data(), *n);
        return *n;
    }
    inline bool CreateSubfolder(const char *) { return true; }
    inline int failChunk = 0;
    inline size_t largestChunk = 0, chunks = 0;
    template<class Produce>
    bool saveChunks(const char *path, Produce produce) {
        auto &v = sim::files[path];
        v.clear();
        largestChunk = chunks = 0;
        bool ok = produce([&](const uint8_t *bytes, size_t count) {
            largestChunk = std::max(largestChunk, count);
            if (++chunks == size_t(failChunk)) return false;
            v.insert(v.end(), bytes, bytes + count);
            return true;
        });
        if (ok) sim::writes.emplace_back(path, v.size());
        return ok;
    }
    inline int saveBufferToFile(const char *path, const void *data, size_t n) {
        const auto *p = (const uint8_t *) data;
        auto &v       = sim::files[path];
        v.assign(p, p + n);
        sim::writes.emplace_back(path, n);
        return int(n);
    }
    inline bool LoadFileRawFS(const char *path, Bytes &out, bool *mediaFailure = nullptr) {
        assert(std::strstr(path, "/meta/iconTex.tga"));
        if (mediaFailure) *mediaFailure = false;
        ++sim::icons;
        sim::advance(32);
        if (sim::ms < sim::filesAvailableAt) return false;
        if (sim::iconFault) {
            const auto fault = sim::iconFault(path);
            if (fault == sim::IconFault::Media && mediaFailure) *mediaFailure = true;
            if (fault == sim::IconFault::Media || fault == sim::IconFault::Missing) return false;
            if (fault == sim::IconFault::Malformed) {
                out.assign(8, 0);
                return true;
            }
        }
        if (!sim::customIcon.empty()) {
            out = sim::customIcon;
            return true;
        }
        out.assign(22, 0);
        out[2]  = 2;
        out[12] = out[14] = 1;
        out[16]           = 32;
        out[21]           = 255;
        return true;
    }
} // namespace FSUtils
