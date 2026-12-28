#pragma once

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

// Every file path and URL used by the production worker resolves in memory.
// The optional local replay populates the same fixtures before the worker starts.
namespace Fixture {
    std::map<std::string, std::string> files;
    std::mutex fileLock;
    std::atomic<unsigned> requests{0}, cancellations{0};
    std::atomic<unsigned> allocations{0}, oversized{0};
    std::atomic<bool> artworkDown{false}, curlInitFails{false};
    std::atomic<bool> pause{false}, waiting{false}, offline{false};

    std::string read(const std::string &path) {
        std::lock_guard<std::mutex> guard(fileLock);
        auto it = files.find(path);
        return it == files.end() ? "" : it->second;
    }

    void write(const std::string &path, std::string data) {
        std::lock_guard<std::mutex> guard(fileLock);
        files[path] = std::move(data);
    }
} // namespace Fixture

namespace FSUtils {
    void CreateSubfolder(const char *) {}

    int32_t LoadFileToMem(const char *path, uint8_t **out, uint32_t *size, uint32_t maxBytes = 64 * 1024 * 1024) {
        auto data = Fixture::read(path);
        if (data.empty()) return -1;
        if (data.size() > maxBytes) {
            ++Fixture::oversized;
            return -2;
        }
        ++Fixture::allocations;
        *size = data.size();
        *out  = (uint8_t *) std::malloc(*size);
        assert(*out);
        std::memcpy(*out, data.data(), *size);
        return *size;
    }

    int32_t saveBufferToFile(const char *path, const void *data, size_t size) {
        Fixture::write(path, std::string((const char *) data, size));
        return size;
    }
} // namespace FSUtils

void DEBUG_FUNCTION_LINE(const char *, ...) {}
void DEBUG_FUNCTION_LINE_VERBOSE(const char *, ...) {}
constexpr int UC_DATATYPE_UNSIGNED_INT = 0;
struct UCSysConfig {
    char name[64];
    int dataType, dataSize;
    void *data;
};
int UCOpen() { return -1; } // English fallback
int UCReadSysConfig(int, int, UCSysConfig *) { return -1; }
void UCClose(int) {}
struct NNResult {
    unsigned value;
};
namespace Fixture {
    std::atomic<bool> initFails{false};
    std::atomic<unsigned> sessions{0};
}
NNResult ACInitialize() {
    if (Fixture::initFails) return {1};
    ++Fixture::sessions;
    return {0};
}
void ACFinalize() { assert(Fixture::sessions.fetch_sub(1) == 1); }
NNResult ACConnect() { return {Fixture::offline ? 1u : 0u}; }
bool NNResult_IsFailure(NNResult r) { return r.value != 0; }

// Exercise curl's write and cancellation callbacks without making requests.
enum {
    CURL_GLOBAL_DEFAULT,
    CURLINFO_RESPONSE_CODE,
    CURLOPT_URL,
    CURLOPT_WRITEFUNCTION,
    CURLOPT_WRITEDATA,
    CURLOPT_NOPROGRESS,
    CURLOPT_PROGRESSFUNCTION,
    CURLOPT_CONNECTTIMEOUT,
    CURLOPT_TIMEOUT,
    CURLOPT_LOW_SPEED_LIMIT,
    CURLOPT_LOW_SPEED_TIME,
    CURLOPT_FOLLOWLOCATION,
    CURLOPT_USERAGENT,
    CURLOPT_NSSL_CONTEXT,
    CURLOPT_MAXREDIRS
};
enum CURLcode { CURLE_OK,
                CURLE_COULDNT_CONNECT,
                CURLE_COULDNT_RESOLVE_HOST,
                CURLE_OPERATION_TIMEDOUT,
                CURLE_FAILED_INIT,
                CURLE_ABORTED_BY_CALLBACK };
struct CURL {
    std::string url;
    long status                                             = 0;
    void *out                                               = nullptr;
    size_t (*write)(char *, size_t, size_t, void *)         = nullptr;
    int (*progress)(void *, double, double, double, double) = nullptr;
};
CURLcode curl_global_init(int) { return CURLE_OK; }
CURL *curl_easy_init() { return Fixture::curlInitFails ? nullptr : new CURL; }
void curl_easy_cleanup(CURL *c) { delete c; }
void curl_easy_getinfo(CURL *c, int, long *status) { *status = c->status; }
void curl_easy_setopt(CURL *, int, long) {}
void curl_easy_setopt(CURL *c, int key, const char *value) {
    if (key == CURLOPT_URL) {
        c->url = value;
    }
}
void curl_easy_setopt(CURL *c, int, std::string *out) { c->out = out; }
void curl_easy_setopt(CURL *c, int, decltype(CURL::write) fn) { c->write = fn; }
void curl_easy_setopt(CURL *c, int, decltype(CURL::progress) fn) { c->progress = fn; }
CURLcode curl_easy_perform(CURL *c) {
    Fixture::requests++;
    assert(c->out && c->write && c->progress && !c->url.empty());
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (Fixture::pause) {
        Fixture::waiting = true;
        if (c->progress(nullptr, 0, 0, 0, 0)) {
            Fixture::waiting = false;
            ++Fixture::cancellations;
            return CURLE_ABORTED_BY_CALLBACK;
        }
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    Fixture::waiting = false;
    if (Fixture::artworkDown && c->url.find("art.gametdb.com") != std::string::npos) return CURLE_COULDNT_CONNECT;
    auto data        = Fixture::read(c->url);
    c->status        = data.empty() ? 404 : 200;
    if (!data.empty()) {
        auto written = c->write(data.data(), 1, data.size(), c->out);
        if (written != data.size()) return CURLE_ABORTED_BY_CALLBACK;
    }
    return CURLE_OK;
}

#ifndef USE_SYSTEM_GD
// The pixel fixture only exercises post-decode handling. No real codec is used.
struct FakeImage {
    static inline int live = 0;
    int width, height;
    FakeImage(int w = 1, int h = 1) : width(w), height(h) { ++live; }
    ~FakeImage() { --live; }
};
using gdImagePtr = FakeImage *;
namespace Fixture {
    // Enough of each header to exercise the real pre-decode size check.
    std::string jpeg(unsigned w = 1, unsigned h = 1) {
        return std::string("\xff\xd8\xff\xc0\0\x08\x08", 7) + char(h >> 8) + char(h) + char(w >> 8) + char(w) + char(1);
    }
    const std::string png("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\1\0\0\0\1", 24);
    std::atomic<unsigned> decodes{0};
}
gdImagePtr gdImageCreateFromJpegPtr(int n, void *data) {
    ++Fixture::decodes;
    std::string sample((char *) data, n);
    if (sample == Fixture::jpeg(800, 400)) return new FakeImage(800, 400);
    if (sample == Fixture::jpeg(400, 1025)) return new FakeImage(400, 1025);
    return sample == Fixture::jpeg() ? new FakeImage : nullptr;
}
gdImagePtr gdImageCreateFromPngPtr(int n, void *data) {
    ++Fixture::decodes;
    return std::string((char *) data, n) == Fixture::png ? new FakeImage : nullptr;
}
int gdImageSX(gdImagePtr image) { return image->width; }
int gdImageSY(gdImagePtr image) { return image->height; }
void gdImageDestroy(gdImagePtr ptr) { delete ptr; }
gdImagePtr gdImageCreateTrueColor(int, int) { return nullptr; }
void gdImageCopy(gdImagePtr, gdImagePtr, int, int, int, int, int, int) { std::abort(); }
void gdImageCopyResampled(gdImagePtr, gdImagePtr, int, int, int, int, int, int, int, int) { std::abort(); }
int gdImageGetTrueColorPixel(gdImagePtr, int, int) { return 0xff0000; }
int gdTrueColorGetRed(int c) { return c >> 16; }
int gdTrueColorGetGreen(int c) { return (c >> 8) & 255; }
int gdTrueColorGetBlue(int c) { return c & 255; }
#endif
