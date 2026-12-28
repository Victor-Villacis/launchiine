// Exercise the actual GameTDB worker, zlib reader, cache and render-thread API.
#include "catalog_platform.h"
#include "game/GameDb.cpp"

#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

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

    void exerciseStreaming() {
        // Stored ZIP members use the same bounded callback and cancellation
        // contract as deflated ones. Force a record across a block boundary.
        const auto xml = std::string(128 * 1024 - 1, ' ') + game("ABCE01", "Sky");
        std::string stored(30, 0);
        auto write32 = [&](size_t offset, uint32_t value) {
            for (size_t i = 0; i < 4; ++i) {
                stored[offset + i] = (char) (value >> (8 * i));
            }
        };
        write32(0, 0x04034b50);
        write32(14, crc32(0, (const Bytef *) xml.data(), xml.size()));
        write32(18, xml.size());
        write32(22, xml.size());
        stored += xml;
        size_t blocks = 0;
        assert(!CatalogArchive::read(stored, [&](const char *, size_t n) {
            assert(n == 128 * 1024);
            ++blocks;
            return true;
        }, [&] { return blocks != 0; }));
        assert(blocks == 1);

        // Both archive formats must report the same single valid record.
        for (auto &zip : {stored, archive(xml, true)}) {
            size_t seen = 0;
            assert(forEachGameInZip(zip, [&](const auto &, const auto &id) {
                assert(id == "ABCE01");
                ++seen;
            }));
            assert(seen == 1);
        }
        size_t count = 0;
        auto pair = archive(game("AAAE01", "A") + game("BBBE01", "B"));
        assert(!forEachGameInZip(pair, [&](const auto &, const auto &) {
            ++count;
            stopRequested = true;
        }));
        stopRequested = false;
        assert(count == 1 && GameDb::metrics().failures == 0);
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

        // A ready selection replaces a pending one without stale network I/O.
        assert(queue.request("obsolete", out).state == State::Pending && !out);
        assert(queue.request("last", out).state == State::Ready);
        assert(queue.takeNext().empty());

        // A changed catalog match invalidates both positive and negative hits.
        assert(queue.request("near", out).state == State::None && !out);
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

        // Re-publishing must neither pin duplicate images nor hide a positive
        // result behind a stale negative. List iterators survive a move.
        queue.publish("last", nullptr);
        assert(queue.request("last", out).state == State::Ready && out == image);
        auto replacement = std::make_shared<GameDb::Cover>();
        queue.publish("last", replacement);
        queue.publish("late", nullptr);
        queue.publish("late", replacement);
        CoverQueue moved(std::move(queue));
        assert(moved.peek("last") == replacement);
        assert(moved.request("late", out).state == State::Ready && out == replacement);
        moved.invalidate("last");
        assert(!moved.peek("last"));
        queue = std::move(moved);
        assert(queue.peek("late") == replacement);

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
        assert(queue.request("1", out).state == State::Pending && !out);
        assert(queue.takeNext() == "1");
        queue = CoverQueue{};
        assert(queue.takeNext().empty());
        assert(image.use_count() == 1); // stale renderer output and all cached references released

        // Repeated page replacement must release images, including the final
        // selected one on shutdown. Track each image through its weak owner.
        std::vector<std::weak_ptr<const GameDb::Cover>> previous;
        for (int page = 0; page < 256; ++page) {
            std::vector<std::string> keys;
            for (int i = 0; i < 15; ++i) keys.push_back(std::to_string(page * 15 + i));
            queue.prefetch(keys);
            assert(queue.request(keys.front(), out).state == State::Pending);
            for (const auto &key : keys) {
                assert(queue.takeNext() == key);
                auto pixels = std::make_shared<GameDb::Cover>();
                pixels->pixels.resize(1024);
                previous.emplace_back(pixels);
                queue.publish(key, std::move(pixels));
            }
            assert(queue.takeNext().empty());
            if (previous.size() > 48) assert(previous[previous.size() - 49].expired());
        }
        auto live = [&] {
            return std::count_if(previous.begin(), previous.end(), [](const auto &p) { return !p.expired(); });
        };
        assert(live() == 48);
        queue = CoverQueue{};
        assert(live() == 0);
    }

    // Compare the indexed cache with a deliberately simple ordered vector.
    // Interleave invalidation, selection, replacement, passive probes and
    // page changes so a stale iterator fails at the operation that caused it.
    void exerciseCoverOrder() {
        CoverQueue queue;
        CoverQueue::Image out;
        std::mt19937 random(2026);
        std::vector<unsigned> oldestFirst;
        std::array<CoverQueue::Image, 80> images{};
        unsigned selected = images.size();
        auto touch = [&](unsigned id) {
            auto pos = std::find(oldestFirst.begin(), oldestFirst.end(), id);
            if (pos != oldestFirst.end()) oldestFirst.erase(pos);
            if (images[id]) oldestFirst.push_back(id);
            if (oldestFirst.size() > 48) {
                images[oldestFirst.front()].reset();
                oldestFirst.erase(oldestFirst.begin());
            }
        };
        for (unsigned step = 0; step < 10000; ++step) {
            const unsigned id = random() % images.size();
            const auto key = std::to_string(id);
            switch (random() % 6) {
                case 0:
                    queue.invalidate(key);
                    images[id].reset();
                    touch(id);
                    break;
                case 1:
                    selected = id;
                    queue.request(key, out);
                    assert(out == images[id]);
                    touch(id);
                    break;
                case 2: {
                    std::vector<std::string> page;
                    for (unsigned i = 0; i < 15; ++i) page.push_back(std::to_string((id + i) % images.size()));
                    queue.prefetch(page);
                    for (unsigned i = 15; i; --i) touch((id + i - 1) % images.size());
                    if (selected < images.size()) touch(selected);
                    break;
                }
                case 3:
                    queue.publish(key, nullptr);
                    break;
                default:
                    images[id] = std::make_shared<GameDb::Cover>();
                    queue.publish(key, images[id]);
                    touch(id);
            }
            for (unsigned i = 0; i < images.size(); ++i) assert(queue.peek(std::to_string(i)) == images[i]);
        }
        std::cout << "PASS 10000 indexed cover operations against reference order\n";
    }

    void exerciseCoverFiles() {
#ifndef USE_SYSTEM_GD
        // The fixture rejects crop and resize allocations. Both paths and an
        // invalid dimension must release the decoded source before returning.
        assert(!jpegToCover(Fixture::jpeg(800, 400), true) && FakeImage::live == 0);
        assert(!jpegToCover(Fixture::jpeg(800, 400)) && FakeImage::live == 0);
        assert(!jpegToCover(Fixture::jpeg(400, 1025)) && FakeImage::live == 0);
#endif
        // A tiny file can claim a huge decoded image. Reject before invoking
        // either codec, even for truncated JPEG segments and a 32-bit PNG size.
        auto previous = Fixture::decodes.load();
        auto huge = Fixture::png;
        huge[16] = 1;
        for (const auto &bad : {huge, Fixture::jpeg(4096, 4096), Fixture::jpeg(0, 1), Fixture::jpeg(1, 8193),
                                Fixture::jpeg().substr(0, 11), std::string("\xff\xd8\xff\xff", 4),
                                std::string("\xff\xd8\xff\xe1\0\0", 6)}) {
            assert(!jpegToCover(bad));
        }
        assert(Fixture::decodes == previous);
        // A damaged local cache must not allocate a file larger than a legal
        // RGB565 cover, nor expand one corrupt row into thousands of strings.
        auto before = Fixture::allocations.load();
        Fixture::write("oversized", std::string(9 + 480 * 1024 * 2, 'x'));
        assert(!loadCover("oversized"));
        assert(Fixture::oversized == 1 && Fixture::allocations == before);
        Fixture::write(CACHE_FILE, std::string(65537, 'x') + "\nBADX" + std::string(65000, '\t') +
                                   "\nGOOD\tTitle\tDescription\tDev\tPub\tYear\tGenre\t1\tGOOD\n");
        Metadata parsed;
        loadCache(parsed);
        assert(parsed.size() == 1 && parsed.count("GOOD"));
        Fixture::write(CACHE_FILE, "");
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

    void exerciseCacheLimits() {
        // Count map nodes, not only input bytes. A valid mixture of metadata
        // and misses can be far smaller than the catalog byte limit.
        std::string text, absent;
        for (unsigned i = 0; i < 9000; ++i) {
            auto key = std::to_string(100000 + i);
            text += i % 2 ? "missing\t" + key + "\t1\n" : key + "\tA\t\t\t\t\t\t\n";
            absent += key + " 1\n";
        }
        Fixture::write(CACHE_FILE, text);
        Fixture::write(MISSING_COVERS_FILE, absent);
        Metadata data;
        loadCache(data);
        loadMissingCovers(1);
        assert(data.size() == 4096 && misses.size() == 4096);
        assert(coverNotOnServer.size() == 8192);

        // Overflowing either count must never truncate the old file.
        misses["extra"] = 1;
        coverNotOnServer["extra"] = 1;
        saveCache(data);
        saveMissingCovers();
        assert(Fixture::read(CACHE_FILE) == text);
        assert(Fixture::read(MISSING_COVERS_FILE) == absent);
        misses.clear();
        coverNotOnServer.clear();
        data.clear();

        // Each row uses a six-byte key, eight tabs and a synopsis. A 64 KiB
        // row is valid. Its newline still counts towards the 16 MiB file.
        auto &synopsis = data["100000"].synopsis;
        synopsis.assign(65536 - 14, 'x');
        saveCache(data);
        auto saved = Fixture::read(CACHE_FILE);
        assert(saved.size() == 65537);
        synopsis += 'x';
        saveCache(data);
        assert(Fixture::read(CACHE_FILE) == saved);
        synopsis.pop_back();
        for (unsigned i = 1; i < 256; ++i) data[std::to_string(100000 + i)].synopsis = synopsis;
        saveCache(data);
        assert(Fixture::read(CACHE_FILE) == saved);
        coverNotOnServer[std::string(63, 'x')] = 1;
        saveMissingCovers();
        assert(Fixture::read(MISSING_COVERS_FILE) == absent);
        coverNotOnServer.clear();
        Fixture::write(CACHE_FILE, "");
        Fixture::write(MISSING_COVERS_FILE, "");
        std::cout << "PASS catalog and artwork miss cache node, row and file bounds\n";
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
        Fixture::write(art + "SKYE.jpg", Fixture::jpeg());
        auto cover = requestCover("SKYEAA");
        assert(cover && cover->width == 1 && cover->height == 1 && cover->pixels.at(0) == 0xf800);
        assert(Fixture::read(coverFile("SKYE")).size() == 10);
        assert(Fixture::read(coverFile("SKYEAA")).empty());
        Fixture::write(std::string(WII_COVER_URL) + "coverHQ/US/GABE01.png", Fixture::png);
        assert(requestCover("T0005000012340000"));
        assert(Fixture::read(coverFile("wii-GABE01")).size() == 10);
        assert(!requestCover("FOXE01"));
        assert(Fixture::read(MISSING_COVERS_FILE).find("FOXE01 ") != std::string::npos);
        auto firstTotals = GameDb::metrics();
        assert(firstTotals.memoryHits == 2 && firstTotals.diskHits == 0 && firstTotals.downloads == 2);
        assert(firstTotals.requests == Fixture::requests && firstTotals.failures == 0); // expected cover 404s
        GameDb::stop();
        assert(GameDb::metrics().requests == 0 && GameDb::metrics().downloads == 0);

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
        auto offline = GameDb::metrics();
        assert(offline.diskHits == 1 && offline.memoryHits == 1 && offline.downloads == 0 && offline.requests == 0);

        // An explicit refresh bypasses the per-title miss cooldown. A
        // corrupt replacement must neither publish new matches nor erase old ones.
        Fixture::write(MANUAL_ZIP, archive(base + extra, false, true));
        refreshGames(all, true);
        GameDb::Info ignored;
        assert(!GameDb::get("LOST01", ignored));
        assert(GameDb::lookupIncomplete() && GameDb::hasInfo("FOXE01"));
        assert(details("FOXE01").title == "Red Fox");
        assert(GameDb::metrics().failures == 1);
        // Good CRC, but an empty or unfinished catalog must not count as
        // a successful lookup, erase a valid result or publish a partial match.
        auto cacheBefore = Fixture::read(CACHE_FILE);
        for (const auto &bad : {game("?", "Bogus"), base + extra + "<game name=\"unfinished\">"}) {
            Fixture::write(MANUAL_ZIP, archive(bad));
            refreshGames(all, true);
            assert(!GameDb::hasInfo("LOST01") && GameDb::lookupIncomplete());
            assert(Fixture::read(CACHE_FILE) == cacheBefore);
        }
        assert(GameDb::metrics().failures == 3);
        Fixture::write(MANUAL_ZIP, archive(base + extra));
        Fixture::write(MANUAL_WII_ZIP, archive(wii, true));
        Fixture::write(art + "FOXE01.jpg", Fixture::jpeg());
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

        // Force the indexed path through the real worker, with duplicate
        // inject names, regional ties, extra subtitles and a wrong sequel.
        Games injects;
        for (size_t i = 0; i < 32; ++i) {
            injects.emplace_back("inject" + std::to_string(i), "Night Sail IV");
        }
        injects.emplace_back("sequel", "Night Sail V");
        injects.emplace_back("subtitle", "Bright Red Sky");
        injects.emplace_back("threshold", "Snow Field Hill Valley");
        Fixture::write(MANUAL_WII_ZIP, archive(wii + game("RACE01", "Winter Holiday Bright Red Sky") + game("SNWE01", "Snow Field Hill"), true));
        refreshGames(injects, true);
        for (size_t i = 0; i < 32; ++i) {
            assert(details(injects[i].first).tdbId == "wii/GABE01");
        }
        assert(!GameDb::hasInfo("sequel"));
        assert(details("subtitle").tdbId == "wii/RACE01");
        assert(details("threshold").tdbId == "wii/SNWE01");
        GameDb::stop();
        Fixture::write(MANUAL_WII_ZIP, archive(wii, true));

        // A launch can interrupt an active download. No queued snapshot or
        // stale status should remain when the next menu starts.
        Fixture::write(MANUAL_ZIP, "");
        Fixture::pause = true;
        GameDb::submit(all, true);
        waitUntil([] { return Fixture::waiting.load(); });
        GameDb::submit(first);
        // A pending update task can still be joining while the catalog
        // transfer is asked to exit. Cancellation alone must wake it.
        GameDb::requestStop();
        GameDb::requestStop();
        waitUntil([] { return !Fixture::waiting.load(); });
        GameDb::stop();
        assert(!Fixture::waiting && !GameDb::busy());
        Fixture::pause = false;
        refreshGames(all);
        assert(details("SKYEAA").title == "Sky Drift 2");
        GameDb::stop();
        // No successful network session may leak through stop or a failed
        // connect. A manual refresh must allow recovery in the same session.
        assert(Fixture::sessions == 0);
        Fixture::initFails = true;
        refreshGames(all, true);
        assert(GameDb::lookupIncomplete() && GameDb::metrics().failures == 1);
        assert(Fixture::sessions == 0 && GameDb::metrics().requests == 0);
        Fixture::initFails = false;
        Fixture::offline = true;
        refreshGames(all, true);
        assert(GameDb::lookupIncomplete() && GameDb::metrics().failures == 2);
        assert(Fixture::sessions == 0 && GameDb::metrics().requests == 0);
        Fixture::offline = false;
        Fixture::write(db, archive(base + extra));
        refreshGames(all, true);
        assert(!GameDb::lookupIncomplete() && Fixture::sessions == 1);
        assert(GameDb::metrics().requests > 0 && GameDb::metrics().failures == 2);
        GameDb::stop();
        assert(Fixture::sessions == 0);
        std::cout << "GameTDB worker PASS\n";
    }

    void exerciseOutage() {
        using Clock = CoverQueue::Clock;
        auto now = Clock::now();
        ArtworkBackoff probe;
        probe.record(CURLE_COULDNT_RESOLVE_HOST, 0, now);
        assert(!probe.blocked(now));
        probe.record(CURLE_OK, 404, now);
        probe.record(CURLE_OPERATION_TIMEDOUT, 200, now);
        assert(!probe.blocked(now)); // Even a 404 confirms connectivity.
        probe.record(CURLE_COULDNT_CONNECT, 0, now);
        assert(probe.blocked(now + std::chrono::seconds(59)));
        assert(!probe.blocked(now + std::chrono::seconds(60)));
        probe.record(CURLE_OK, 200, now);
        assert(probe.consecutive == 0);

        // Expiration alone never wakes an idle worker. A new selection or
        // prefetch can retry, even if the same title remains highlighted.
        CoverQueue queue;
        CoverQueue::Image out;
        queue.request("same", out);
        queue.publish("same", nullptr, now + std::chrono::seconds(60));
        assert(queue.takeNext().empty() && queue.request("same", out).state == GameDb::CoverState::None);
        queue.publish("same", nullptr, now);
        auto again = queue.request("same", out);
        assert(again.state == GameDb::CoverState::Pending && again.wakeWorker);
        queue.request("", out);
        queue.publish("next", nullptr, now);
        queue.prefetch({"next"});
        assert(queue.takeNext() == "next");

        // A low-memory failure after cooldown must leave the worker free to
        // service other jobs, even without a curl handle for this request.
        artwork.record(CURLE_COULDNT_CONNECT, 0, now - std::chrono::seconds(90));
        Fixture::curlInitFails = true;
        GameDb::startCoverWorker();
        assert(!requestCover("HEAP01"));
        assert(GameDb::metrics().failures == 1 && GameDb::metrics().requests == 0);
        GameDb::stop();
        assert(artwork.consecutive == 0);
        Fixture::curlInitFails = false;

        // The real worker must still serve disk artwork behind a full window
        // of unavailable titles. Only HTTP misses can reach missing.txt.
        Fixture::artworkDown = true;
        const auto before = Fixture::read(MISSING_COVERS_FILE);
        Fixture::write(coverFile("HERE01"), std::string("LCV1\0\1\0\1xy", 10));
        std::vector<std::string> keys;
        for (int i = 10; i < 55; ++i) keys.push_back("LOST" + std::to_string(i));
        keys.push_back("HERE01");
        GameDb::startCoverWorker();
        GameDb::prefetchCovers(keys);
        waitUntil([] { return GameDb::peekCover("HERE01") != nullptr; });
        assert(GameDb::metrics().requests == 2 && GameDb::metrics().failures == 2 && GameDb::metrics().diskHits == 1);
        assert(!requestCover("LOST10") && !requestCover("LOST54"));
        assert(Fixture::read(MISSING_COVERS_FILE) == before);
        Fixture::artworkDown = false;
        Fixture::write(std::string(COVER_URL) + "coverHQ/US/LOST54.jpg", Fixture::jpeg());
        Fixture::write(MANUAL_ZIP, archive(game("LOST54", "Recovered")));
        refreshGames({{"LOST54", "Recovered"}}, true);
        assert(requestCover("LOST54") && GameDb::metrics().downloads == 1);
        GameDb::stop();
        assert(Fixture::sessions == 0 && FakeImage::live == 0);
        std::cout << "PASS artwork outage, local hits, cooldown and forced retry\n";
    }

    void exerciseChurn() {
        const Games games{{"SLOW01", "Slow"}, {"FAST01", "Fast"}, {"MISS01", "Miss"}};
        Fixture::write(CACHE_FILE, "SLOW01\tSlow\t\t\t\t\t\t\tSLOW01\nFAST01\tFast\t\t\t\t\t\t\tFAST01\nMISS01\tMiss\t\t\t\t\t\t\tMISS01\n");
        Fixture::write(coverFile("FAST01"), std::string("LCV1\0\1\0\1xy", 10));
        const auto url = std::string(COVER_URL) + "coverHQ/US/";
        Fixture::write(url + "SLOW01.jpg", Fixture::jpeg());
        refreshGames(games);
        auto previous = Fixture::cancellations.load();
        Fixture::pause = true;
        GameDb::prefetchCovers({"SLOW01", "FAST01"});
        waitUntil([] { return Fixture::waiting.load(); });
        // The selected disk hit must resolve even while all transfers are
        // blocked. The cancelled prefetch must retry without a negative hit.
        auto selected = requestCover("FAST01");
        assert(selected && Fixture::cancellations == previous + 1);
        waitUntil([] { return Fixture::waiting.load(); });
        assert(GameDb::metrics().failures == 0 && GameDb::metrics().diskHits == 1);
        Fixture::pause = false;
        waitUntil([] { return GameDb::peekCover("SLOW01") != nullptr; });
        assert(GameDb::metrics().downloads == 1 && GameDb::metrics().requests == 2);
        assert(Fixture::read(MISSING_COVERS_FILE).find("SLOW01") == std::string::npos);
        // Oversized HTTP artwork is a transient failure, never a 404 or a
        // reason to enter the decoder. A later session can recover.
        const auto decodes = Fixture::decodes.load();
        Fixture::write(url + "MISS01.jpg", std::string(8 * 1024 * 1024 + 1, 'x'));
        assert(!requestCover("MISS01") && Fixture::decodes == decodes);
        assert(GameDb::metrics().failures == 1 && GameDb::metrics().requests == 3);
        assert(Fixture::read(MISSING_COVERS_FILE).find("MISS01") == std::string::npos);
        GameDb::stop();
        assert(selected.use_count() == 1 && Fixture::sessions == 0);
        Fixture::write(url + "MISS01.jpg", Fixture::jpeg());
        refreshGames(games);
        assert(requestCover("MISS01"));
        GameDb::stop();
        assert(Fixture::sessions == 0 && FakeImage::live == 0);
        std::cout << "PASS interrupted prefetch, disk priority, HTTP limits and retry\n";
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
    Metadata donor;
    donor["ABCE01"].tdbId = "wii/GABE01";
    assert(coverSource(donor, "ABCE01") == "wii/GABE01");
    assert(coverSource(donor, "wiiu/ABCE01") == "ABCE01");
    assert(coverSource(donor, "wii/GABE01") == "wii/GABE01");
    assert(coverSource(donor, "wiiu/../file").empty());
    if (argc == 3) {
        return replay(argv[1], argv[2]);
    }
    if (argc != 1) {
        return 2;
    }
    exerciseStreaming();
    exerciseCoverQueue();
    exerciseCoverOrder();
    exerciseCoverFiles();
    exerciseCacheLimits();
    exerciseWorker();
    exerciseChurn();
    exerciseOutage();
}
