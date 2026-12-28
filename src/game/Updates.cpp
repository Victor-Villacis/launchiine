#include "Updates.h"
#include "UpdateBadges.h"
#include "UpdateList.h"
#include "fs/FSUtils.h"
#include "utils/logger.h"

#include "CurlInit.h"
#include <atomic>
#include <coreinit/mcp.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <future>
#include <memory>
#include <mutex>
#include <nn/ac.h>
#include <nsysnet/nssl.h>
#include <string>
#include <utility>

namespace {
    constexpr const char *SETTINGS_DIR = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *CACHE_FILE   = "fs:/vol/external01/wiiu/launchiine/updates.txt";
    constexpr const char *TAGAYA_URL   = "https://tagaya.wup.shop.nintendo.net/tagaya/versionlist";
    using UpdateList::Cache;

    UpdateBadges badges;
    std::mutex workerLock;
    std::future<void> worker;
    std::atomic<bool> stopRequested{false};

    Cache loadCache() {
        uint8_t *buffer = nullptr;
        uint32_t size   = 0;
        auto result     = FSUtils::LoadFileToMem(CACHE_FILE, &buffer, &size);
        std::unique_ptr<uint8_t, decltype(&std::free)> bytes(buffer, &std::free);
        if (result <= 0 || !bytes || size > UpdateList::MAX_BYTES) {
            return {};
        }
        return UpdateList::parseCache({reinterpret_cast<const char *>(bytes.get()), size});
    }

    void saveCache(const Cache &cache) {
        std::string text = "checked " + std::to_string((long long) cache.checkedAt) + "\n";
        char line[32];
        for (auto const &x : cache.latest) {
            snprintf(line, sizeof(line), "%08X %u\n", x.first, x.second);
            text += line;
        }
        FSUtils::CreateSubfolder(SETTINGS_DIR);
        if (FSUtils::saveBufferToFile(CACHE_FILE, (void *) text.data(), text.size()) != (int32_t) text.size()) {
            DEBUG_FUNCTION_LINE("Failed to write %s", CACHE_FILE);
        }
    }

    size_t onData(char *data, size_t size, size_t count, void *user) {
        auto *out = (std::string *) user;
        if (stopRequested || size == 0 || out->size() > UpdateList::MAX_BYTES || count > (UpdateList::MAX_BYTES - out->size()) / size) {
            return 0;
        }
        out->append(data, size * count);
        return size * count;
    }

    int onProgress(void *, double, double, double, double) {
        return stopRequested ? 1 : 0; // non zero aborts the transfer
    }

    bool download(NSSLContextHandle ssl, const std::string &url, std::string &out) {
        CURL *curl = curl_easy_init();
        if (curl == nullptr) {
            DEBUG_FUNCTION_LINE("curl_easy_init failed");
            return false;
        }
        out.clear();
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_NSSL_CONTEXT, ssl);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_PROGRESSFUNCTION, onProgress);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 4L);

        CURLcode res  = curl_easy_perform(curl);
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        curl_easy_cleanup(curl);

        DEBUG_FUNCTION_LINE("GET %s -> curl %d, HTTP %ld, %d bytes", url.c_str(), (int) res, httpCode, (int) out.size());
        return !stopRequested && res == CURLE_OK && httpCode == 200 && !out.empty();
    }

    const char *regionName() {
        alignas(0x40) static MCPSysProdSettings settings;
        int32_t mcp = MCP_Open();
        if (mcp < 0) {
            return "USA";
        }
        memset(&settings, 0, sizeof(settings));
        MCPError err = MCP_GetSysProdSettings(mcp, &settings);
        MCP_Close(mcp);
        if (err < 0) {
            DEBUG_FUNCTION_LINE("MCP_GetSysProdSettings failed: %08X", err);
            return "USA";
        }
        switch (settings.product_area) {
            case MCP_REGION_JAPAN:
                return "JPN";
            case MCP_REGION_EUROPE:
                return "EUR";
            default:
                return "USA";
        }
    }

    // "NN" is the country-independent list for this console region.
    bool fetchList(NSSLContextHandle ssl, Cache &cache) {
        const std::string path = std::string("/") + regionName() + "/NN";
        std::string xml;
        if (!download(ssl, TAGAYA_URL + path + "/latest_version", xml)) {
            return false;
        }
        auto version = UpdateList::field(xml, "<version>", "</version>");
        auto host    = UpdateList::field(xml, "<fqdn>", "</fqdn>");
        uint64_t listVersion;
        if (!UpdateList::number(version, listVersion) || version.size() > 20 ||
            host.empty() || host.size() > 253 || host.front() == '.' || host.find("..") != host.npos ||
            host.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-.") != host.npos) {
            return false;
        }
        std::string url = "https://" + std::string(host) + "/tagaya/versionlist" + path + "/list/" + std::string(version) + ".versionlist";
        if (stopRequested || !download(ssl, url, xml)) {
            return false;
        }
        cache.latest = UpdateList::parse(xml);
        return !cache.latest.empty();
    }

    bool fetchLatest(Cache &cache) {
        NNResult acInit = ACInitialize();
        if (NNResult_IsFailure(acInit)) {
            DEBUG_FUNCTION_LINE("ACInitialize failed: %08X", acInit.value);
            return false;
        }
        NNResult connected = ACConnect();
        if (NNResult_IsFailure(connected) || stopRequested) {
            DEBUG_FUNCTION_LINE("ACConnect failed: %08X", connected.value);
            ACFinalize();
            return false;
        }

        bool ok = false;
        NSSLInit();
        NSSLContextHandle ssl = NSSLCreateContext(0);
        if (ssl < 0) {
            DEBUG_FUNCTION_LINE("NSSLCreateContext failed: %08X", ssl);
        } else {
            for (int32_t ca = NSSL_SERVER_CERT_GROUP_NINTENDO_FIRST; ca <= NSSL_SERVER_CERT_GROUP_NINTENDO_LAST; ca++) {
                NSSLAddServerPKI(ssl, (NSSLServerCertId) ca);
            }

            ok = fetchList(ssl, cache);
            NSSLDestroyContext(ssl);
        }
        NSSLFinish();
        ACFinalize();
        return ok;
    }

    void run(bool force, bool first) {
        if (first) {
            auto disk = loadCache();
            if (!disk.latest.empty()) {
                const bool fresh = !force && disk.fresh(time(nullptr));
                badges.publish(std::move(disk.latest), disk.checkedAt, fresh ? Updates::Status::Cached : Updates::Status::Checking);
                if (fresh) {
                    return;
                }
            }
        }
        if (stopRequested) {
            return;
        }
        Cache next;
        if (!curlInitialized() || !fetchLatest(next)) {
            if (!stopRequested) {
                badges.fail();
            }
            return;
        }
        if (!stopRequested) {
            next.checkedAt = time(nullptr);
            saveCache(next);
            badges.publish(std::move(next.latest), next.checkedAt, Updates::Status::Online);
        }
    }

    // The caller holds workerLock. The previous task only leaves Checking on
    // its last publication, so user retries cannot overlap a live transfer.
    bool schedule(bool force) {
        if (!badges.begin()) {
            return false;
        }
        worker = std::async(std::launch::async, run, force, !worker.valid());
        return true;
    }
} // namespace

void Updates::start() {
    std::lock_guard<std::mutex> guard(workerLock);
    if (!worker.valid()) {
        stopRequested = false;
        schedule(false);
    }
}

bool Updates::refresh() {
    std::lock_guard<std::mutex> guard(workerLock);
    return !stopRequested && schedule(true);
}

Updates::Snapshot Updates::snapshot() {
    return badges.snapshot();
}

void Updates::observe(const MCPTitleListType *records, size_t count) {
    std::lock_guard<std::mutex> guard(workerLock);
    if (!stopRequested) {
        badges.observe(records, count);
    }
}

void Updates::stop() {
    std::lock_guard<std::mutex> guard(workerLock);
    stopRequested = true;
    if (worker.valid()) {
        DEBUG_FUNCTION_LINE("Waiting for the update check to stop");
        worker.wait();
        worker = {};
    }
    badges.reset();
}

bool Updates::hasUpdate(uint64_t titleId) {
    return badges.hasUpdate(titleId);
}

uint32_t Updates::generation() {
    return badges.generation();
}
