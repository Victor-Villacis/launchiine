#include "GameDb.h"
#include "CatalogArchive.h"
#include "CoverHeader.h"
#include "CoverQueue.h"
#include "GameDbMatch.h"
#include "fs/FSUtils.h"
#include "utils/logger.h"

#include "CurlInit.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <coreinit/time.h>
#include <coreinit/userconfig.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <future>
#include <gd.h>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <nn/ac.h>
#include <set>
#include <string_view>
#include <type_traits>
#include <utility>
#include <zlib.h>

namespace {
    constexpr const char *DIR_PATH       = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *COVER_DIR      = "fs:/vol/external01/wiiu/launchiine/covers";
    constexpr const char *CACHE_FILE     = "fs:/vol/external01/wiiu/launchiine/gamedb8.txt";
    constexpr const char *MANUAL_ZIP     = "fs:/vol/external01/wiiu/launchiine/wiiutdb.zip";
    constexpr const char *MANUAL_WII_ZIP = "fs:/vol/external01/wiiu/launchiine/wiitdb.zip";
    constexpr const char *DB_URL         = "http://www.gametdb.com/wiiutdb.zip?LANG=";
    constexpr const char *COVER_URL      = "http://art.gametdb.com/wiiu/";
    //! Wii and GameCube games, for injects (Virtual Console titles made from a Wii/GC game)
    constexpr const char *WII_DB_URL    = "http://www.gametdb.com/wiitdb.zip?LANG=EN&FALLBACK=TRUE&WIIWARE=TRUE&GAMECUBE=TRUE";
    constexpr const char *WII_COVER_URL = "http://art.gametdb.com/wii/";
    //! the database changes slowly; look again for missing games after a week
    constexpr int64_t RECHECK_SECONDS = 7 * 24 * 60 * 60;

    std::mutex lock;
    std::condition_variable wake;
    std::map<std::string, GameDb::Info> infos;
    // The render thread replaces this snapshot. Parsing and cache I/O never hold lock.
    using Library = std::map<std::string, std::string>;
    Library pendingGames;
    bool forceRefresh = false, refreshing = false;
    std::map<std::string, int64_t> misses;          // worker only, per title instead of a global cooldown
    std::map<std::string, std::string> wantedNames; // key -> title name (matched when the id is unknown)
    CoverQueue covers;
    //! covers GameTDB does not have (every address answered 404), kept on the SD card so they
    //! are not asked for again at every start; looked for again after RECHECK_SECONDS
    constexpr const char *MISSING_COVERS_FILE = "fs:/vol/external01/wiiu/launchiine/covers/missing.txt";
    std::map<std::string, int64_t> coverNotOnServer; // id -> when it was found missing
    bool wiiIncomplete = false;                      // the Wii / GameCube download failed
    std::atomic<bool> incomplete{false};
    std::atomic<uint32_t> changeCounter{0};
    std::atomic<bool> stopRequested{false};
    // Only one worker issues network requests. The render thread may cancel
    // its current cover, never a catalog download, when selection changes.
    std::string activeCover; // guarded by lock
    std::atomic<bool> interruptCover{false};
    std::future<void> worker;
    bool networkFailed = false;
    bool connected     = false; // owned and released by the catalog worker
    std::atomic<uint32_t> memoryHits{0}, diskHits{0}, downloads{0}, requests{0}, failures{0};

    // Only the worker touches this circuit breaker. The two cover paths share
    // a host. The catalog has a separate host and must remain available.
    struct ArtworkBackoff {
        using Clock          = CoverQueue::Clock;
        unsigned consecutive = 0;
        Clock::time_point retry{};

        void record(CURLcode code, long http, Clock::time_point now = Clock::now()) {
            // A stalled body can time out after receiving HTTP 200 headers.
            if (code == CURLE_OPERATION_TIMEDOUT || code == CURLE_FAILED_INIT ||
                (!http && (code == CURLE_COULDNT_CONNECT || code == CURLE_COULDNT_RESOLVE_HOST))) {
                ++consecutive;
                retry = now + std::chrono::seconds(60);
            } else {
                *this = {};
            }
        }

        bool blocked(Clock::time_point now = Clock::now()) const {
            return consecutive >= 2 && now < retry;
        }
    } artwork;

    std::string coverFile(const std::string &id) {
        return std::string(COVER_DIR) + "/" + id + ".lcv";
    }

    // FSUtils returns DMA-aligned storage allocated with memalign. Keep its
    // lifetime scoped to the copy into a string or the decoded cover.
    using FileBuffer = std::unique_ptr<uint8_t[], decltype(&std::free)>;

    FileBuffer loadBuffer(const char *path, uint32_t &size, uint32_t limit) {
        uint8_t *raw = nullptr;
        auto result  = FSUtils::LoadFileToMem(path, &raw, &size, limit);
        FileBuffer bytes(raw, &std::free);
        if (result <= 0) {
            bytes.reset();
        }
        return bytes;
    }

    bool loadFile(const char *path, std::string &out, uint32_t limit) {
        uint32_t size = 0;
        auto bytes    = loadBuffer(path, size, limit);
        if (!bytes) {
            return false;
        }
        out.assign(reinterpret_cast<const char *>(bytes.get()), size);
        return true;
    }

    //! JPEG/PNG -> RGB565 at most COVER_MAX_W wide. File: "LCV1", width, height (u16), pixels.
    constexpr int COVER_MAX_W = 480, COVER_MAX_H = 1024;
    //! frontOnly: a full box (back, spine, front side by side) is cut to its front, the right
    //! part (GameCube case: 136 mm front, 14 mm spine)
    std::shared_ptr<GameDb::Cover> jpegToCover(const std::string &jpeg, bool frontOnly = false) {
        using Image = std::unique_ptr<std::remove_pointer_t<gdImagePtr>, decltype(&gdImageDestroy)>;
        bool png    = false;
        if (!CoverHeader::supported(jpeg, png)) return nullptr;
        Image image(png ? gdImageCreateFromPngPtr((int) jpeg.size(), (void *) jpeg.data()) : gdImageCreateFromJpegPtr((int) jpeg.size(), (void *) jpeg.data()), &gdImageDestroy);
        if (!image) {
            return nullptr;
        }
        int w = gdImageSX(image.get()), h = gdImageSY(image.get());
        if (!CoverHeader::fits(w, h)) {
            return nullptr;
        }
        if (frontOnly && w > h) {
            int frontW = w * 136 / 286;
            if (!frontW) return nullptr;
            Image front(gdImageCreateTrueColor(frontW, h), &gdImageDestroy);
            if (!front) {
                return nullptr;
            }
            gdImageCopy(front.get(), image.get(), 0, 0, w - frontW, 0, frontW, h);
            image = std::move(front);
            w     = frontW;
        }
        if (w > COVER_MAX_W) {
            int nh = h * COVER_MAX_W / w;
            if (!nh || nh > COVER_MAX_H) return nullptr;
            Image scaled(gdImageCreateTrueColor(COVER_MAX_W, nh), &gdImageDestroy);
            if (!scaled) {
                return nullptr;
            }
            gdImageCopyResampled(scaled.get(), image.get(), 0, 0, 0, 0, COVER_MAX_W, nh, w, h);
            image = std::move(scaled);
            w     = COVER_MAX_W;
            h     = nh;
        }
        if (w <= 0 || h <= 0 || h > COVER_MAX_H) {
            return nullptr;
        }
        auto cover    = std::make_shared<GameDb::Cover>();
        cover->width  = w;
        cover->height = h;
        cover->pixels.resize((size_t) w * h);
        uint16_t *px = cover->pixels.data();
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                // Small PNG covers may use a palette and have no true-color rows.
                int c = gdImageGetTrueColorPixel(image.get(), x, y);
                *px++ = (uint16_t) (((gdTrueColorGetRed(c) >> 3) << 11) | ((gdTrueColorGetGreen(c) >> 2) << 5) | (gdTrueColorGetBlue(c) >> 3));
            }
        }
        return cover;
    }

    void saveCover(const std::string &path, const GameDb::Cover &cover) {
        std::vector<uint8_t> data(8 + cover.pixels.size() * 2);
        memcpy(&data[0], "LCV1", 4);
        data[4] = cover.width >> 8;
        data[5] = cover.width & 0xFF;
        data[6] = cover.height >> 8;
        data[7] = cover.height & 0xFF;
        memcpy(&data[8], cover.pixels.data(), cover.pixels.size() * 2); // big endian, like the GPU wants
        FSUtils::CreateSubfolder(COVER_DIR);
        if (FSUtils::saveBufferToFile(path.c_str(), data.data(), data.size()) != (int32_t) data.size()) {
            ++failures;
            DEBUG_FUNCTION_LINE("Failed to write a cached cover");
        }
    }

    std::shared_ptr<GameDb::Cover> loadCover(const std::string &path) {
        uint32_t size = 0;
        auto buffer   = loadBuffer(path.c_str(), size, 8 + COVER_MAX_W * COVER_MAX_H * 2);
        if (!buffer || size <= 8 || memcmp(buffer.get(), "LCV1", 4) != 0) {
            return nullptr;
        }
        uint16_t w = (buffer[4] << 8) | buffer[5], h = (buffer[6] << 8) | buffer[7];
        if (w == 0 || w > COVER_MAX_W || h == 0 || h > COVER_MAX_H || size != 8 + (uint32_t) w * h * 2) {
            return nullptr;
        }
        auto cover    = std::make_shared<GameDb::Cover>();
        cover->width  = w;
        cover->height = h;
        cover->pixels.resize((size_t) w * h);
        memcpy(cover->pixels.data(), buffer.get() + 8, (size_t) w * h * 2);
        return cover;
    }

    //! GameTDB language code of the console language
    const char *languageCode() {
        static const char *codes[12] = {"JA", "EN", "FR", "DE", "IT", "ES", "ZHCN", "KO", "NL", "PT", "RU", "ZHTW"};
        uint32_t language            = 1;
        int32_t handle               = UCOpen();
        if (handle >= 0) {
            alignas(0x40) uint32_t value = 1;
            alignas(0x40) UCSysConfig config;
            memset(&config, 0, sizeof(config));
            strncpy(config.name, "cafe.language", sizeof(config.name) - 1);
            config.dataType = UC_DATATYPE_UNSIGNED_INT;
            config.dataSize = sizeof(value);
            config.data     = &value;
            if (UCReadSysConfig(handle, 1, &config) == 0 && value < 12) {
                language = value;
            }
            UCClose(handle);
        }
        return codes[language];
    }

    // ---- cache file: "ID\ttitle\tsynopsis\tdeveloper\tpublisher\tyear\tgenre\tplayers\n" ----

    // Bound the number of nodes as well as bytes. Millions of tiny, valid
    // rows otherwise fit in a file whose storage alone looks inexpensive.
    constexpr size_t MAX_CACHE_RECORDS = 8192;
    constexpr size_t MAX_INFO_ROW      = 64 * 1024;
    constexpr size_t MAX_INFO_BYTES    = 16 * 1024 * 1024;
    constexpr size_t MAX_MISS_ROW      = 64;
    constexpr size_t MAX_MISS_BYTES    = 1024 * 1024;

    // Apply the same limits on write, before growing the string or opening
    // the old cache. Row limits exclude the newline, file limits include it.
    bool appendRow(std::string &text, std::initializer_list<std::string_view> fields, char separator, size_t rowLimit, size_t fileLimit) {
        if (!fields.size() || fields.size() - 1 > rowLimit || text.size() >= fileLimit) return false;
        size_t bytes = fields.size() - 1;
        for (auto field : fields) {
            if (field.size() > rowLimit - bytes) return false;
            bytes += field.size();
        }
        if (bytes >= fileLimit - text.size()) return false;
        bool first = true;
        for (auto field : fields) {
            if (!first) text += separator;
            first = false;
            for (char c : field) {
                if (c == '\t' || c == '\r') c = ' ';
                if (c == '\n') c = '\x1F'; // preserve synopsis line breaks
                text += c;
            }
        }
        text += '\n';
        return true;
    }

    std::vector<std::string> splitTabs(const std::string &line) {
        std::vector<std::string> fields;
        size_t start = 0;
        while (true) {
            if (fields.size() == 9) return {}; // never expand a damaged row into unbounded strings
            size_t tab = line.find('\t', start);
            fields.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
            if (tab == std::string::npos) {
                break;
            }
            start = tab + 1;
        }
        return fields;
    }

    void loadCache(std::map<std::string, GameDb::Info> &out) {
        std::string text;
        if (!loadFile(CACHE_FILE, text, MAX_INFO_BYTES)) {
            return;
        }
        size_t pos = 0;
        while (pos < text.size() && !stopRequested && out.size() + misses.size() < MAX_CACHE_RECORDS) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) {
                end = text.size();
            }
            if (end - pos > MAX_INFO_ROW) {
                pos = end + 1;
                continue;
            }
            std::string line = text.substr(pos, end - pos);
            pos              = end + 1;
            auto f           = splitTabs(line);
            if (f.size() == 3 && f[0] == "missing") {
                misses[f[1]] = strtoll(f[2].c_str(), nullptr, 10);
                continue;
            }
            if (f.size() < 8 || f[0].empty()) {
                continue;
            }
            for (auto &c : f[2]) {
                if (c == '\x1F') {
                    c = '\n';
                }
            }
            out[f[0]] = {f[1], f[2], f[3], f[4], f[5], f[6], f[7], f.size() > 8 && !f[8].empty() ? f[8] : f[0]};
        }
    }

    void saveCache(const std::map<std::string, GameDb::Info> &data) {
        if (data.size() > MAX_CACHE_RECORDS || misses.size() > MAX_CACHE_RECORDS - data.size()) return;
        std::string text;
        for (const auto &miss : misses) {
            if (!appendRow(text, {"missing", miss.first, std::to_string((long long) miss.second)}, '\t', MAX_INFO_ROW, MAX_INFO_BYTES)) return;
        }
        for (const auto &x : data) {
            const auto &i = x.second;
            if (!appendRow(text, {x.first, i.title, i.synopsis, i.developer, i.publisher, i.year, i.genre, i.players, i.tdbId},
                           '\t', MAX_INFO_ROW, MAX_INFO_BYTES)) return;
        }
        FSUtils::CreateSubfolder(DIR_PATH);
        if (FSUtils::saveBufferToFile(CACHE_FILE, (void *) text.data(), text.size()) != (int32_t) text.size()) {
            ++failures;
            DEBUG_FUNCTION_LINE("Failed to write %s", CACHE_FILE);
        }
    }

    // ---- network ----

    template<size_t Limit>
    size_t onData(char *data, size_t size, size_t count, void *user) {
        auto *out = (std::string *) user;
        if (size == 0 || out->size() >= Limit || count > (Limit - out->size()) / size || stopRequested || interruptCover) {
            return 0;
        }
        out->append(data, size * count);
        return size * count;
    }

    int onProgress(void *, double, double, double, double) {
        return stopRequested || interruptCover ? 1 : 0;
    }

    bool networkUp() {
        if (connected) {
            return true;
        }
        if (networkFailed) {
            return false;
        }
        auto init = ACInitialize();
        if (NNResult_IsFailure(init)) {
            DEBUG_FUNCTION_LINE("GameTDB ACInitialize failed: %08X", init.value);
            ++failures;
            networkFailed = true;
            return false;
        }
        NNResult res = ACConnect();
        if (stopRequested || NNResult_IsFailure(res) || !curlInitialized()) {
            ACFinalize();
            if (!stopRequested) {
                DEBUG_FUNCTION_LINE("GameTDB network setup failed, ACConnect: %08X", res.value);
                ++failures;
                networkFailed = true;
            }
            return false;
        }
        connected = true;
        return true;
    }

    //! status: the HTTP status (0 when there was no answer, e.g. no network or a timeout)
    bool download(const std::string &url, std::string &out, long *status = nullptr) {
        if (status != nullptr) {
            *status = 0;
        }
        if (stopRequested || interruptCover || !networkUp()) {
            return false;
        }
        CURL *curl = curl_easy_init();
        if (curl == nullptr) {
            // An expired retry cannot be reused. It would immediately put this
            // same selection back at the front of the queue.
            if (status) artwork.record(CURLE_FAILED_INIT, 0);
            ++failures;
            return false;
        }
        out.clear();
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, status ? onData<8 * 1024 * 1024> : onData<32 * 1024 * 1024>);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_PROGRESSFUNCTION, onProgress);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        // Allow large catalogs more time than artwork, with a separate stall limit.
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, status ? 20L : 900L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 512L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, status ? 8L : 30L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "launchiine (Wii U)");
        ++requests;
        CURLcode res  = curl_easy_perform(curl);
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        curl_easy_cleanup(curl);
        DEBUG_FUNCTION_LINE_VERBOSE("GET %s -> curl %d, HTTP %ld, %d bytes", url.c_str(), (int) res, httpCode, (int) out.size());
        if (stopRequested || interruptCover) return false;
        if (status != nullptr) {
            artwork.record(res, httpCode);
            *status = res == CURLE_OK ? httpCode : 0;
        }
        bool ok = res == CURLE_OK && httpCode == 200 && !out.empty();
        if (!ok && !stopRequested && !(status && *status == 404)) {
            ++failures;
            DEBUG_FUNCTION_LINE("GameTDB %s failed: curl %d, HTTP %ld", status ? "cover" : "catalog", (int) res, httpCode);
        }
        return ok;
    }

    bool getArchive(const char *path, const std::string &url, std::string &zip) {
        return loadFile(path, zip, 64 * 1024 * 1024) || download(url, zip);
    }

    // The callback builds provisional matches only. Publish after the final
    // CRC, successful record validation and a final cancellation check.
    template<class OnGame>
    bool forEachGameInZip(const std::string &zip, OnGame onGame) {
        GameDbMatch::RecordStream records;
        auto cancelled = [] { return stopRequested.load(); };
        auto feed      = [&](const char *data, size_t len) { return records.feed(data, len, onGame, cancelled); };
        if (CatalogArchive::read(zip, feed, cancelled) && records.complete() && !cancelled()) {
            return true;
        }
        if (!cancelled()) {
            ++failures;
            DEBUG_FUNCTION_LINE("Invalid GameTDB archive or game records");
        }
        return false;
    }

    void matchWiiByName(std::map<std::string, GameDb::Info> &out) {
        struct Wanted {
            std::string key;
            std::vector<std::string> words;
            float score = 0.0f;
            int rank    = -1;
            GameDb::Info info;
        };
        std::vector<Wanted> wanted;
        for (auto &x : wantedNames) {
            if (out.count(x.first) != 0) {
                continue;
            }
            Wanted w;
            w.key   = x.first;
            w.words = GameDbMatch::matchWords(x.second);
            if (!w.words.empty()) {
                DEBUG_FUNCTION_LINE_VERBOSE("Looking for \"%s\" in the Wii/GameCube database", x.second.c_str());
                wanted.push_back(std::move(w));
            }
        }
        if (wanted.empty() || stopRequested) {
            return;
        }
        std::string zip;
        if (!getArchive(MANUAL_WII_ZIP, WII_DB_URL, zip)) {
            wiiIncomplete = true;
            return;
        }
        GameDbMatch::NameIndex index(wanted);
        int games = 0;
        bool ok   = forEachGameInZip(zip, [&](const std::string &game, const std::string &tdbId) {
            games++;
            std::string name = GameDbMatch::localizedText(game, "<locale lang=\"EN\">", "title");
            if (name.empty()) {
                name = GameDbMatch::tagAttribute(game, "game", "name");
            }
            if (name.empty()) {
                return;
            }
            auto words = GameDbMatch::matchWords(name);
            index.candidates(words, [&](size_t i) {
                auto &w     = wanted[i];
                float score = GameDbMatch::nameScore(w.words, words);
                if (score < GameDbMatch::NameIndex::MIN_SCORE || score < w.score) {
                    return;
                }
                int rank = GameDbMatch::regionRank(tdbId);
                if (score == w.score && rank <= w.rank) {
                    return;
                }
                w.score = score;
                w.rank  = rank;
                w.info  = GameDbMatch::readGame(game, "<locale lang=\"EN\">");
                if (w.info.title.empty()) {
                    w.info.title = name;
                }
                w.info.tdbId = "wii/" + tdbId;
              });
          });
        if (!ok) {
            wiiIncomplete = true;
            return;
        }
        int found = 0;
        for (auto &w : wanted) {
            if (w.score > 0.0f) {
                found++;
                DEBUG_FUNCTION_LINE_VERBOSE("\"%s\" -> %s \"%s\" (%d%%)", wantedNames.at(w.key).c_str(), w.info.tdbId.c_str(), w.info.title.c_str(), (int) (w.score * 100));
                out[w.key] = std::move(w.info);
            } else {
                DEBUG_FUNCTION_LINE_VERBOSE("\"%s\": not in the Wii/GameCube database", wantedNames.at(w.key).c_str());
            }
        }
        DEBUG_FUNCTION_LINE("GameTDB Wii/GameCube: %d of %d found by name in %d games", found, (int) wanted.size(), games);
    }

    bool readDatabase(const char *lang, const std::set<std::string> &ids, std::map<std::string, GameDb::Info> &out) {
        std::string zip;
        if (!getArchive(MANUAL_ZIP, std::string(DB_URL) + lang, zip)) {
            return false;
        }
        std::map<std::string, GameDb::Info> pending;
        GameDbMatch::Matcher matcher(ids, lang, wantedNames, pending);
        if (!forEachGameInZip(zip, [&](const auto &game, const auto &id) { matcher.add(game, id); })) {
            return false;
        }
        out.swap(pending);
        DEBUG_FUNCTION_LINE("GameTDB (%s): %d of %d games found", lang, (int) out.size(), (int) ids.size());
        return true;
    }

    //! console language first, every empty field filled from English
    bool loadDatabase(const std::set<std::string> &ids, std::map<std::string, GameDb::Info> &out) {
        std::string lang = languageCode();
        std::map<std::string, GameDb::Info> english;
        if (!readDatabase("EN", ids, english)) {
            return false;
        }
        if (stopRequested) return false;
        if (lang == "EN") {
            out.swap(english);
            matchWiiByName(out);
            return true;
        }
        std::map<std::string, GameDb::Info> local;
        readDatabase(lang.c_str(), ids, local); // without it English is still fine
        if (stopRequested) return false;
        out.swap(english);
        matchWiiByName(out);
        for (const auto &x : local) {
            auto found = out.find(x.first);
            if (found != out.end()) {
                GameDbMatch::applyTranslation(found->second, x.second);
            }
        }
        return true;
    }

    // Metadata and artwork use the same retry policy. Ignore future
    // timestamps if the console clock has moved backwards.
    bool recentMiss(int64_t since, int64_t now) {
        return since > 0 && since <= now && now - since < RECHECK_SECONDS;
    }

    void loadMissingCovers(int64_t now) {
        std::string text;
        if (!loadFile(MISSING_COVERS_FILE, text, MAX_MISS_BYTES)) {
            return;
        }
        size_t pos = 0, kept = 0;
        while (pos < text.size() && !stopRequested && coverNotOnServer.size() < MAX_CACHE_RECORDS) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) {
                end = text.size();
            }
            if (end - pos > MAX_MISS_ROW) {
                pos = end + 1;
                continue;
            }
            std::string line = text.substr(pos, end - pos);
            pos              = end + 1;
            size_t space     = line.find(' ');
            if (space == std::string::npos || space == 0) {
                continue;
            }
            std::string id = line.substr(0, space);
            int64_t since  = strtoll(line.c_str() + space + 1, nullptr, 10);
            if (recentMiss(since, now)) {
                coverNotOnServer[id] = since;
                kept++;
            }
        }
        DEBUG_FUNCTION_LINE("Covers not on GameTDB: %u (asked again after a week)", (uint32_t) kept);
    }

    void saveMissingCovers() {
        if (coverNotOnServer.size() > MAX_CACHE_RECORDS) return;
        std::string text;
        for (const auto &entry : coverNotOnServer) {
            if (!appendRow(text, {entry.first, std::to_string((long long) entry.second)}, ' ', MAX_MISS_ROW, MAX_MISS_BYTES)) return;
        }
        FSUtils::CreateSubfolder(COVER_DIR);
        if (FSUtils::saveBufferToFile(MISSING_COVERS_FILE, (void *) text.data(), text.size()) != (int32_t) text.size()) {
            ++failures;
            DEBUG_FUNCTION_LINE("Failed to write %s", MISSING_COVERS_FILE);
        }
    }

    //! notOnServer: true when every address answered 404, so the cover does not exist (not a
    //! network problem, a timeout or a broken image, which are tried again at the next start)
    std::shared_ptr<GameDb::Cover> downloadCover(const std::string &fullId, const std::string &savePath, bool &notOnServer) {
        notOnServer = false;

        //! "wii/G2RE08": a Wii / GameCube cover (PNG), otherwise a Wii U one (JPEG)
        bool wii       = fullId.rfind("wii/", 0) == 0;
        std::string id = wii ? fullId.substr(4) : fullId;
        if (!GameDbMatch::validId(id)) {
            return nullptr; // no usable catalog match, e.g. a local fallback key
        }
        char region = id[3];
        std::vector<std::string> regions;
        if (region == 'J') {
            regions = {"JA", "US"};
        } else if (region == 'P') {
            regions = {"EN", "PT", "FR", "DE", "ES", "IT", "US"};
        } else {
            regions = {"US", "EN"};
        }
        //! GameCube games only have small fronts: try the full box in high quality before
        bool gameCube                   = wii && !id.empty() && (id[0] == 'G' || id[0] == 'D');
        std::vector<const char *> kinds = {"coverHQ", "coverM"};
        if (gameCube) {
            kinds.push_back("coverfullHQ");
        }
        kinds.push_back("cover");
        for (const char *kind : kinds) {
            for (auto &r : regions) {
                if (stopRequested || interruptCover) return nullptr;
                std::string data;
                long status = 0;
                if (download(std::string(wii ? WII_COVER_URL : COVER_URL) + kind + "/" + r + "/" + id + (wii ? ".png" : ".jpg"), data, &status)) {
                    auto cover = jpegToCover(data, strcmp(kind, "coverfullHQ") == 0);
                    if (cover == nullptr) {
                        ++failures;
                        DEBUG_FUNCTION_LINE("Could not decode a GameTDB cover");
                        return nullptr;
                    }
                    ++downloads;
                    saveCover(savePath, *cover);
                    return cover;
                }
                if (networkFailed || status != 404) {
                    return nullptr;
                }
            }
        }
        notOnServer = !stopRequested && !interruptCover;
        return nullptr;
    }

    using Metadata = std::map<std::string, GameDb::Info>;

    std::string coverSource(const Metadata &data, const std::string &key) {
        // A specific catalog edition must bypass metadata attached to an
        // installed title that reused its product code (such as an inject).
        if (key.rfind("wiiu/", 0) == 0) return GameDbMatch::validId(key.substr(5)) ? key.substr(5) : "";
        if (key.rfind("wii/", 0) == 0) return GameDbMatch::validId(key.substr(4)) ? key : "";
        auto it        = data.find(key);
        std::string id = it == data.end() ? key : it->second.tdbId;
        if (GameDbMatch::validId(id)) {
            return id;
        }
        return id.rfind("wii/", 0) == 0 && GameDbMatch::validId(id.substr(4)) ? id : "";
    }

    // One worker owns all parsing, disk and network state. Updating the render
    // thread's snapshot while a download runs only replaces the next request.
    void refresh(const Library &library, bool force, Metadata &data) {
        const int64_t now = time(nullptr);
        wantedNames.clear();
        std::set<std::string> ids;
        for (const auto &game : library) {
            auto miss   = misses.find(game.first);
            bool recent = miss != misses.end() && recentMiss(miss->second, now);
            if (force || (!data.count(game.first) && !recent)) {
                wantedNames.insert(game);
                ids.insert(game.first);
            }
        }
        if (ids.empty() || stopRequested) {
            return;
        }
        if (force) {
            networkFailed = false;
            artwork       = {};
            coverNotOnServer.clear();
            saveMissingCovers();
            std::lock_guard<std::mutex> guard(lock);
            covers.retryMissing();
        }
        wiiIncomplete = false;
        Metadata fresh;
        if (!loadDatabase(ids, fresh) || stopRequested) {
            incomplete = true;
            DEBUG_FUNCTION_LINE("GameTDB unavailable, keeping cached details");
            return;
        }
        for (const auto &id : ids) {
            auto item = fresh.find(id);
            if (item != fresh.end()) {
                misses.erase(id);
                data[id] = std::move(item->second);
            } else if (!wiiIncomplete && !data.count(id)) {
                misses[id] = now;
            }
        }
        incomplete = wiiIncomplete;
        saveCache(data);
        std::lock_guard<std::mutex> guard(lock);
        for (const auto &id : ids) {
            if (coverSource(infos, id) != coverSource(data, id)) {
                covers.invalidate(id);
            }
            auto info = data.find(id);
            if (info != data.end()) {
                infos[id] = info->second;
            }
        }
    }

    // Resolve the catalog ID before constructing a file path. Only an
    // unambiguous HTTP miss is persisted across sessions.
    CoverQueue::Image resolveCover(const std::string &source, CoverQueue::Clock::time_point &retry) {
        if (source.empty()) {
            return nullptr;
        }
        const std::string file = coverFile(source.rfind("wii/", 0) == 0 ? "wii-" + source.substr(4) : source);
        auto image             = loadCover(file);
        if (image) {
            ++diskHits;
            return image;
        }
        if (networkFailed || coverNotOnServer.count(source)) {
            return nullptr;
        }
        if (artwork.blocked()) {
            retry = artwork.retry;
            return nullptr;
        }
        bool notOnServer = false;
        image            = downloadCover(source, file, notOnServer);
        if (artwork.consecutive) retry = artwork.retry;
        if (notOnServer) {
            coverNotOnServer[source] = time(nullptr);
            saveMissingCovers();
        }
        return image;
    }

    void run() {
        Metadata data;
        loadCache(data);
        loadMissingCovers(time(nullptr));
        {
            std::lock_guard<std::mutex> guard(lock);
            infos = data;
            changeCounter++;
        }
        // Take one job under lock. A new snapshot can change cover IDs, so
        // resolve it before taking more requests from the cover queue.
        while (!stopRequested) {
            Library library;
            bool force = false;
            std::string key;
            {
                std::unique_lock<std::mutex> guard(lock);
                while (!stopRequested && pendingGames.empty()) {
                    key = covers.takeNext();
                    if (!key.empty()) {
                        break;
                    }
                    wake.wait(guard);
                }
                if (stopRequested) {
                    break;
                }
                if (!pendingGames.empty()) {
                    library.swap(pendingGames);
                    refreshing = true;
                    force      = std::exchange(forceRefresh, false);
                } else {
                    activeCover = key;
                }
            }

            if (!library.empty()) {
                refresh(library, force, data);
                std::lock_guard<std::mutex> guard(lock);
                refreshing = false;
                changeCounter++;
            } else {
                auto retry = CoverQueue::Clock::time_point::max();
                auto image = resolveCover(coverSource(data, key), retry);
                std::lock_guard<std::mutex> guard(lock);
                activeCover.clear();
                const bool cancelled = interruptCover.exchange(false);
                // A superseded request has no result. Treating it as missing
                // would hide valid artwork until a restart or manual refresh.
                if (image || !cancelled) {
                    covers.publish(key, std::move(image), retry);
                    changeCounter++;
                }
            }
        }
        if (connected) {
            ACFinalize();
            connected = false;
        }
    }
} // namespace

std::string GameDb::idFromProductCode(const std::string &productCode) {
    //! "WUP-P-AMKE/0001": the last 4 characters of the product code and of the company code
    size_t slash = productCode.find('/');
    if (slash == std::string::npos && productCode.size() == 10 && productCode.rfind("WUP-", 0) == 0 && productCode[5] == '-') {
        auto id = productCode.substr(6);
        return GameDbMatch::validId(id) ? id : "";
    }
    if (slash == std::string::npos || slash < 4 || productCode.size() < slash + 3) {
        return "";
    }
    std::string product = productCode.substr(slash - 4, 4);
    std::string company = productCode.substr(productCode.size() - 2);
    for (char c : product + company) {
        if (!isalnum((unsigned char) c)) {
            return "";
        }
    }
    return product + company;
}

void GameDb::submit(const std::vector<std::pair<std::string, std::string>> &games, bool force) {
    Library next;
    for (const auto &game : games) {
        if (!game.first.empty() && !game.second.empty() && game.second != "<unknown>") {
            next.insert(game);
        }
    }
    if (next.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> guard(lock);
        pendingGames.swap(next);
        forceRefresh |= force;
        if (!activeCover.empty()) interruptCover = true;
    }
    startCoverWorker();
    wake.notify_one();
}

std::shared_ptr<GameDb::Cover> GameDb::localPoster(const std::string &key) {
    if (key.empty() || key.size() > 16 || key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != key.npos) return nullptr;
    return loadCover("fs:/vol/external01/wiiu/launchiine/emulator-art/" + key + ".lcv");
}

void GameDb::startCoverWorker() {
    if (!worker.valid()) {
        stopRequested = false;
        worker        = std::async(std::launch::async, run);
    }
}

bool GameDb::busy() {
    std::lock_guard<std::mutex> guard(lock);
    return refreshing || !pendingGames.empty();
}

bool GameDb::lookupIncomplete() {
    return incomplete;
}

bool GameDb::hasInfo(const std::string &id) {
    std::lock_guard<std::mutex> guard(lock);
    return infos.count(id) != 0;
}

GameDb::Metrics GameDb::metrics() {
    return {memoryHits, diskHits, downloads, requests, failures};
}

void GameDb::requestStop() {
    {
        std::lock_guard<std::mutex> guard(lock);
        stopRequested = true;
    }
    wake.notify_all();
}

void GameDb::stop() {
    requestStop();
    if (worker.valid()) {
        worker.wait();
        worker            = {};
        const auto counts = metrics();
        DEBUG_FUNCTION_LINE("Covers: %u memory hits, %u disk hits, %u downloaded. GameTDB: %u requests, %u failures",
                            (unsigned) counts.memoryHits, (unsigned) counts.diskHits, (unsigned) counts.downloads, (unsigned) counts.requests, (unsigned) counts.failures);
        memoryHits = diskHits = downloads = requests = failures = 0;
        std::lock_guard<std::mutex> guard(lock);
        incomplete = false;
        pendingGames.clear();
        forceRefresh = refreshing = networkFailed = false;
        misses.clear();
        wantedNames.clear();
        coverNotOnServer.clear();
        artwork = {};
        covers  = CoverQueue{};
        infos.clear();
        ++changeCounter;
    }
}

bool GameDb::get(const std::string &id, Info &out) {
    std::lock_guard<std::mutex> guard(lock);
    auto it = infos.find(id);
    if (it == infos.end()) {
        return false;
    }
    out = it->second;
    return true;
}

GameDb::CoverState GameDb::getCover(const std::string &id, std::shared_ptr<const Cover> &out) {
    std::lock_guard<std::mutex> guard(lock);
    auto request = covers.request(id, out);
    if (request.state == CoverState::Ready) {
        ++memoryHits;
    } else if (request.wakeWorker) {
        if (!activeCover.empty() && activeCover != id) interruptCover = true;
        wake.notify_one();
    }
    return request.state;
}

std::shared_ptr<const GameDb::Cover> GameDb::peekCover(const std::string &id) {
    std::lock_guard<std::mutex> guard(lock);
    return covers.peek(id);
}

void GameDb::prefetchCovers(const std::vector<std::string> &ids) {
    std::lock_guard<std::mutex> guard(lock);
    covers.prefetch(ids);
    wake.notify_one();
}

uint32_t GameDb::generation() {
    return changeCounter;
}
