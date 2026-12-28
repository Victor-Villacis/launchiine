// Exercise the actual GameTDB worker, zlib reader, cache and render-thread API.
#include "catalog_platform.h"
#include "game/GameDb.cpp"

#include <fstream>
#include <iostream>
#include <iterator>

namespace {
    using Games = std::vector<std::pair<std::string, std::string>>;

    template<class Predicate>
    void waitUntil(Predicate ready) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (!ready()) {
            assert(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void refreshGames(const Games &games, bool force = false) {
        GameDb::submit(games, force);
        waitUntil([] { return !GameDb::busy(); });
    }

    GameDb::Info details(const std::string &key) {
        GameDb::Info info;
        bool ok = GameDb::get(key, info);
        assert(ok);
        return info;
    }

    std::shared_ptr<const GameDb::Cover> requestCover(const std::string &key) {
        std::shared_ptr<const GameDb::Cover> image;
        waitUntil([&] { return GameDb::getCover(key, image) != GameDb::CoverState::Pending; });
        return image;
    }

    // Minimal one-member ZIP, including a central directory. The Wii fixture
    // uses a trailing descriptor like catalogs produced by streaming writers.
    std::string archive(const std::string &xml, bool descriptor = false, bool badCrc = false) {
        z_stream stream{};
        int result = deflateInit2(&stream, 1, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        assert(result == Z_OK);
        std::string compressed(deflateBound(&stream, xml.size()), 0);
        stream.next_in   = (Bytef *) xml.data();
        stream.avail_in  = xml.size();
        stream.next_out  = (Bytef *) compressed.data();
        stream.avail_out = compressed.size();
        result           = deflate(&stream, Z_FINISH);
        assert(result == Z_STREAM_END);
        compressed.resize(stream.total_out);
        deflateEnd(&stream);

        auto little = [](uint32_t n, int bytes = 4) {
            std::string out;
            for (int i = 0; i < bytes; ++i) {
                out += (char) (n >> (8 * i));
            }
            return out;
        };
        const std::string filename = "catalog.xml";
        std::string fields = little(20, 2) + little(descriptor ? 8 : 0, 2) + little(8, 2) + little(0);
        std::string sizes = little(crc32(0, (const Bytef *) xml.data(), xml.size()) ^ badCrc) + little(compressed.size()) + little(xml.size());
        std::string zip = little(0x04034b50) + fields + (descriptor ? std::string(12, 0) : sizes) + little(filename.size()) + filename + compressed;
        if (descriptor) {
            zip += little(0x08074b50) + sizes;
        }
        std::string directory = little(0x02014b50) + little(20, 2) + fields + sizes + little(filename.size()) + std::string(14, 0) + filename;
        return zip + directory + little(0x06054b50) + little(0) + little(1, 2) + little(1, 2) + little(directory.size()) + little(zip.size()) + little(0, 2);
    }

    std::string game(const std::string &id, const std::string &title) {
        return "<game name=\"fixture\"><id>" + id + "</id><locale lang=\"EN\"><title>" + title + "</title><synopsis>One&#10;Two</synopsis></locale></game>";
    }

    void exerciseCoverQueue() {
        using State = GameDb::CoverState;
        CoverQueue queue;
        CoverQueue::Image out;
        auto image = std::make_shared<GameDb::Cover>();

        // Replace obsolete pages, coalesce repeated selections and give the TV
        // priority even when the same key is also in the prefetch window.
        queue.prefetch({"old"});
        queue.prefetch({"near", "", "selected", "near", "last"});
        assert(queue.request("", out).state == State::None);
        auto first = queue.request("selected", out);
        assert(first.state == State::Pending && first.wakeWorker);
        assert(!queue.request("selected", out).wakeWorker);
        assert(queue.takeNext() == "selected");
        queue.publish("selected", image);
        assert(queue.request("selected", out).state == State::Ready && out == image);
        assert(queue.takeNext() == "near");
        queue.publish("near", nullptr);
        assert(queue.takeNext() == "last");
        queue.publish("last", image);
        assert(queue.takeNext().empty());

        // A changed catalog match invalidates both positive and negative hits.
        assert(queue.request("near", out).state == State::None);
        queue.invalidate("near");
        assert(queue.request("near", out).state == State::Pending);
        assert(queue.takeNext() == "near");
        queue.publish("near", nullptr);
        queue.retryMissing();
        assert(queue.takeNext() == "near");
        queue.publish("near", image);
        queue.invalidate("near");
        assert(queue.takeNext() == "near");
        queue.publish("near", image);

        // Three full pages fit. A hit promotes the oldest entry before the
        // 49th insert, so the next-oldest entry is the one that needs a read.
        queue = CoverQueue{};
        std::vector<std::string> pages;
        for (int i = 0; i < 49; ++i) {
            pages.push_back(std::to_string(i));
        }
        queue.prefetch(pages);
        for (int i = 0; i < 48; ++i) {
            assert(queue.takeNext() == pages[i]);
            queue.publish(pages[i], image);
        }
        assert(queue.request("0", out).state == State::Ready);
        assert(queue.takeNext() == "48");
        queue.publish("48", image);
        assert(queue.request("0", out).state == State::Ready);
        assert(queue.request("1", out).state == State::Pending);
        assert(queue.takeNext() == "1");
        queue = CoverQueue{};
        assert(queue.takeNext().empty());
        assert(image.use_count() == 2); // only the test and renderer retain it
    }

    void exerciseCoverFiles() {
#ifndef USE_SYSTEM_GD
        // The fixture rejects crop and resize allocations. Both paths and an
        // invalid dimension must release the decoded source before returning.
        assert(!jpegToCover("wide", true) && FakeImage::live == 0);
        assert(!jpegToCover("wide") && FakeImage::live == 0);
        assert(!jpegToCover("tall") && FakeImage::live == 0);
#endif
        // Malformed headers and pixel counts must not yield partial textures.
        const std::string raw("LCV1\0\1\0\1xy", 10);
        for (auto bad : {std::string(""), raw.substr(0, 8), raw.substr(0, 9), raw + "x",
                         std::string("X") + raw.substr(1), std::string("LCV1\0\0\0\1xy", 10)}) {
            Fixture::write("cover", bad);
            assert(!loadCover("cover"));
        }
        Fixture::write("cover", raw);
        auto valid = loadCover("cover");
        assert(valid && valid->width == 1 && valid->height == 1);
        saveCover("roundtrip", *valid);
        assert(Fixture::read("roundtrip") == raw);
    }

    void exerciseWorker() {
        constexpr int64_t week = 7 * 24 * 60 * 60;
        assert(recentMiss(1, week));
        assert(!recentMiss(1, week + 1));
        assert(!recentMiss(0, 1));
        assert(!recentMiss(2, 1));
        assert(GameDb::idFromProductCode("WUP-P-SKYE") == "SKYE");
        assert(GameDb::idFromProductCode("WUP-P-SKYE/00AA") == "SKYEAA");
        assert(GameDb::idFromProductCode("WUP-P-../X").empty());
        const Games first{{"FOXE01", "Red Fox"}, {"LOST01", "Lost Crown"}};
        Games all = first;
        all.emplace_back("SKYEAA", "Sky Drift 2");
        all.emplace_back("T0005000012340000", "Night Sail IV");
        auto base = game("FOXE01", "Red Fox") + game("SKYE", "Sky Drift 2");
        auto extra = game("LOST01", "Lost Crown");
        // Split the first <game token across two 128 KiB inflate chunks.
        auto wii = std::string(128 * 1024 - 3, ' ') + game("GABP01", "Night Sail 4") + game("GABE01", "Night Sail 4");
        auto db = std::string(DB_URL) + "EN";
        Fixture::write(db, archive(base));
        Fixture::write(MANUAL_WII_ZIP, archive(wii, true));

        // Hold the first transfer until two newer snapshots have arrived.
        Fixture::pause = true;
        GameDb::submit(first);
        waitUntil([] { return Fixture::waiting.load(); });
        assert(GameDb::busy());
        GameDb::submit({{"OLDX01", "Outdated snapshot"}});
        GameDb::submit(all);
        Fixture::pause = false;
        waitUntil([] { return !GameDb::busy(); });
        assert(Fixture::requests == 2);
        assert(details("FOXE01").title == "Red Fox");
        assert(details("SKYEAA").tdbId == "SKYE");
        assert(details("T0005000012340000").tdbId == "wii/GABE01");
        assert(Fixture::read(CACHE_FILE).find("OLDX01") == std::string::npos);
        assert(Fixture::read(CACHE_FILE).find("missing\tLOST01\t") != std::string::npos);

        // Broken raw covers must be discarded. Test pixel conversion and
        // cache naming against the resolved short eShop ID.
        Fixture::write(coverFile("SKYE"), std::string("LCV1\xff\xff\xff\xffxx", 10));
        auto art = std::string(COVER_URL) + "coverHQ/US/";
        Fixture::write(art + "SKYE.jpg", "red");
        auto cover = requestCover("SKYEAA");
        assert(cover && cover->width == 1 && cover->height == 1 && cover->pixels.at(0) == 0xf800);
        assert(Fixture::read(coverFile("SKYE")).size() == 10);
        assert(Fixture::read(coverFile("SKYEAA")).empty());
        Fixture::write(std::string(WII_COVER_URL) + "coverHQ/US/GABE01.png", "\x89PNGfixture");
        assert(requestCover("T0005000012340000"));
        assert(Fixture::read(coverFile("wii-GABE01")).size() == 10);
        assert(!requestCover("FOXE01"));
        assert(Fixture::read(MISSING_COVERS_FILE).find("FOXE01 ") != std::string::npos);
        GameDb::stop();

        // Remove the catalogs and HTTP responses. Known metadata, valid art
        // and recent misses should all survive a normal restart offline.
        Fixture::write(db, "");
        Fixture::write(MANUAL_WII_ZIP, "");
        Fixture::write(art + "SKYE.jpg", "");
        unsigned previous = Fixture::requests;
        refreshGames(all);
        assert(details("FOXE01").synopsis == "One\nTwo");
        assert(details("T0005000012340000").tdbId == "wii/GABE01");
        assert(requestCover("SKYEAA"));
        assert(!requestCover("FOXE01"));
        assert(Fixture::requests == previous);

        // An explicit refresh bypasses the per-title miss cooldown. A
        // corrupt replacement must neither publish new matches nor erase old ones.
        Fixture::write(MANUAL_ZIP, archive(base + extra, false, true));
        refreshGames(all, true);
        GameDb::Info ignored;
        assert(!GameDb::get("LOST01", ignored));
        assert(GameDb::lookupIncomplete() && GameDb::hasInfo("FOXE01"));
        assert(details("FOXE01").title == "Red Fox");
        Fixture::write(MANUAL_ZIP, archive(base + extra));
        Fixture::write(MANUAL_WII_ZIP, archive(wii, true));
        Fixture::write(art + "FOXE01.jpg", "red");
        refreshGames(all, true);
        assert(details("LOST01").title == "Lost Crown");
        assert(requestCover("FOXE01"));
        assert(!GameDb::lookupIncomplete());
        assert(Fixture::read(CACHE_FILE).find("missing\tLOST01\t") == std::string::npos);
        GameDb::stop();

        // A stale miss should expire naturally. A clock correction that
        // leaves a timestamp in the future must not suppress a lookup.
        Fixture::write(CACHE_FILE, "missing\tLOST01\t1\nmissing\tFOXE01\t4102444800\n");
        std::string truncated = archive(wii, true);
        truncated.resize(truncated.size() - 18); // only the end-record signature survives
        Fixture::write(MANUAL_WII_ZIP, truncated);
        refreshGames(all);
        assert(details("LOST01").title == "Lost Crown");
        assert(details("FOXE01").title == "Red Fox");
        assert(!GameDb::get("T0005000012340000", ignored));
        assert(Fixture::read(CACHE_FILE).find("T0005000012340000") == std::string::npos);
        GameDb::stop();

        // A late CRC failure in the streamed catalog must discard tentative
        // matches and allow retry, even if the final game was already parsed.
        Fixture::write(CACHE_FILE, "");
        Fixture::write(MANUAL_WII_ZIP, archive(wii, true, true));
        refreshGames(all);
        assert(!GameDb::get("T0005000012340000", ignored));
        assert(Fixture::read(CACHE_FILE).find("T0005000012340000") == std::string::npos);
        Fixture::write(MANUAL_WII_ZIP, archive(wii, true));
        refreshGames(all);
        assert(details("T0005000012340000").tdbId == "wii/GABE01");
        GameDb::stop();

        // A launch can interrupt an active download. No queued snapshot or
        // stale status should remain when the next menu starts.
        Fixture::write(MANUAL_ZIP, "");
        Fixture::pause = true;
        GameDb::submit(all, true);
        waitUntil([] { return Fixture::waiting.load(); });
        GameDb::submit(first);
        GameDb::stop();
        assert(!Fixture::waiting && !GameDb::busy());
        Fixture::pause = false;
        refreshGames(all);
        assert(details("SKYEAA").title == "Sky Drift 2");
        GameDb::stop();
        std::cout << "GameTDB worker PASS\n";
    }

    // Optional offline comparison. Only aggregate counts leave this process.
    int replay(const char *wiiUPath, const char *wiiPath) {
        auto load = [](const char *path) {
            std::ifstream file(path, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(file), {});
        };
        auto wiiU = load(wiiUPath), wii = load(wiiPath);
        if (wiiU.empty() || wii.empty()) {
            return 2;
        }
        Fixture::write(MANUAL_ZIP, std::move(wiiU));
        Fixture::write(MANUAL_WII_ZIP, std::move(wii));
        Games games;
        std::string line;
        while (std::getline(std::cin, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            auto sep = line.find('\t');
            if (sep != std::string::npos && sep > 0 && sep + 1 < line.size()) {
                games.emplace_back(line.substr(0, sep), line.substr(sep + 1));
            }
        }
        if (games.empty()) {
            return 2;
        }
        refreshGames(games);
        size_t native = 0, legacy = 0;
        for (const auto &entry : games) {
            GameDb::Info info;
            if (GameDb::get(entry.first, info)) {
                if (info.tdbId.rfind("wii/", 0) == 0) {
                    ++legacy;
                } else {
                    ++native;
                }
            }
        }
        GameDb::stop();
        assert(!Fixture::requests);
        std::cout << "matched=" << native + legacy << "/" << games.size() << " WiiU=" << native << " Wii/GameCube=" << legacy << "\n";
        return 0;
    }
} // namespace

int main(int argc, char **argv) {
    if (argc == 3) {
        return replay(argv[1], argv[2]);
    }
    if (argc != 1) {
        return 2;
    }
    exerciseCoverQueue();
    exerciseCoverFiles();
    exerciseWorker();
}
