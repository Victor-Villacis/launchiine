// Deterministic, single-threaded scheduler. The real loader, event queue, metadata
// cache parser and writer are compiled in. OS, MCP, ACP, SD and graphics are simulated.
#include "game/GameList.cpp"
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
    using namespace sim;
    struct Result {
        int count = 0, names = 0, icons = 0, initial = -1, callCount = 0;
        int64_t firstFull = -1, elapsed = 0, stopAt = -1;
        bool fullCachePreserved = true;
    };
    struct Boot {
        std::string label;
        Scenario first;
        Scenario last;
        int64_t readyAt   = 4000;
        int64_t cancelAt  = -1;
        bool failFirst    = false;
        bool seedCache    = false;
        bool pause        = false;
        int64_t regressAt = -1;
        int64_t recoverAt = -1;
    };
    void check(bool pass, const std::string &what) {
        if (!pass) throw std::runtime_error(what + " at " + std::to_string(ms) + "ms");
    }
    void verifyChunkedCache() {
        files.clear();
        writes.clear();
        IconCache icons;
        Bytes tga(18 + 128 * 128 * 4);
        tga[2] = 2;
        tga[12] = tga[14] = 128;
        tga[16] = 32;
        tga[17] = 40;
        for (size_t i = 0; i < 999; ++i) {
            tga[18] = uint8_t(i);
            icons[gameId(i)] = IconBytes(tga);
        }
        FSUtils::failChunk = 2;
        saveIconCache(icons);
        assert(writes.empty() && FSUtils::chunks == 2 && loadIconCache().size() == 3);
        FSUtils::failChunk = 0;
        saveIconCache(icons);
        assert(writes.size() == 1 && files[ICON_CACHE_FILE].size() == 65500438);
        assert(FSUtils::largestChunk == 262144 && FSUtils::chunks == 250);
        auto loaded = loadIconCache();
        assert(loaded.size() == 999);
        for (size_t i = 0; i < 999; ++i) {
            tga[18] = uint8_t(i);
            assert(loaded.at(gameId(i)).matches(tga));
        }
        files.clear();
        writes.clear();
        puts("999 icons PASS: 250 chunks, 256 KiB peak output buffer, failed write and full retry");
    }

    // The worker should follow a moving selection, including a filtered view
    // that no longer shows every job. Change the view during a metadata read.
    // Independent oracle: use the original rank formula and scan all remaining
    // jobs. A focus change must never skip, duplicate or reorder a tie.
    void verifyFocusChurn() {
        constexpr size_t width = GamePicker::PER_PAGE;
        TitleLoadOrder tie;
        std::vector<uint64_t> ids;
        for (size_t i = 0; i < 3 * width; ++i) ids.push_back(gameId(i));
        tie.setLayout(ids);
        tie.append(2, ids.back());
        tie.append(1, ids.front());
        tie.append(0, ids[2 * width]);
        for (auto expected : {0u, 2u, 1u}) {
            check(tie.take(ids[width]) == expected, "forward page or left-to-right tie broken");
        }
        check(tie.empty(), "unexpected jobs after tie");
        tie.append(3, gameId(100));
        check(tie.take(0) == 3 && tie.empty(), "late job after draining queue");

        std::mt19937 random(227);
        for (size_t n : {1, 14, 15, 16, 31, 181, 317, 999}) {
            TitleLoadOrder order;
            std::vector<size_t> jobs, positions(n);
            std::vector<uint64_t> layout;
            auto append = [&](size_t first, size_t last) {
                for (size_t i = first; i < last; ++i) {
                    jobs.push_back(i);
                    order.append(i, gameId(i));
                }
            };
            append(0, (n + 1) / 2);
            for (size_t step = 0; step < n; ++step) {
                if (step == n / 3) append((n + 1) / 2, n);
                if (step % 11 == 0) {
                    // Include empty layouts, duplicate cells, finished jobs,
                    // missing IDs and titles published before their jobs arrive.
                    layout.clear();
                    if (step % 55 != 0) {
                        for (size_t i = 0; i < n; ++i) {
                            if (random() % 4) layout.push_back(gameId(i));
                            if (random() % 17 == 0) layout.push_back(gameId(i));
                        }
                        std::shuffle(layout.begin(), layout.end(), random);
                    }
                    order.setLayout(layout);
                    for (size_t i = 0; i < n; ++i) positions[i] = layout.size() + i;
                    for (size_t i = 0; i < layout.size(); ++i) positions[layout[i] - gameId(0)] = i;
                }
                const size_t selected = random() % n;
                const size_t focusPage = positions[selected] < layout.size() ? positions[selected] / width : 0;
                auto rank = [&](size_t index) {
                    const size_t page = positions[index] / width;
                    const size_t distance = page > focusPage ? (page - focusPage) * 2 - 1 : (focusPage - page) * 2;
                    return distance * width + positions[index] % width;
                };
                auto next = std::min_element(jobs.begin(), jobs.end(), [&](size_t a, size_t b) { return rank(a) < rank(b); });
                check(!order.empty() && order.take(gameId(selected)) == *next, "focus churn priority mismatch");
                jobs.erase(next);
            }
            check(order.empty(), "duplicate job after focus churn");
        }
        puts("Focus churn PASS: forward ties, late arrivals, partial layouts and per-job focus changes");
    }

    void verifyPagePriority() {
        ms = 0;
        files.clear();
        scanLog.clear();
        acps = counts = 0;
        active        = [] { return Scenario{49, 49, 0}; };
        GameList loader;
        std::vector<uint64_t> order, shown;
        for (int i = 0; i < 49; ++i) order.push_back(gameId(i));
        loader.setDisplayOrder(order);
        loader.titleUpdated.fn = [&](gameInfo *item) { shown.push_back(item->titleId); };
        step                   = [&] {
            loader.pollEvents();
            if (acps == 1) {
                loader.setFocusTitle(gameId(47));
                loader.setDisplayOrder({gameId(47), gameId(48), gameId(46)});
            } else if (acps == 4) {
                loader.setFocusTitle(gameId(31));
                loader.setDisplayOrder(order);
            }
        };
        check(loader.load(gameId(19)) == 49, "wrong priority run count");
        step   = {};
        active = {};
        loader.pollEvents();
        std::vector<uint64_t> expected{gameId(15), gameId(47), gameId(48), gameId(46)};
        for (int i = 30; i <= 45; ++i) expected.push_back(gameId(i));
        for (int i = 16; i < 30; ++i) expected.push_back(gameId(i));
        for (int i = 0; i < 15; ++i) expected.push_back(gameId(i));
        check(shown == expected, "loader lost focus order or duplicated a job on reorder");
    }

    // A fully loaded worker can be several frames ahead of texture creation.
    // The readiness marker must not overtake a paused or backlogged frame.
    void verifyRenderBacklog() {
        ms = counts = 0;
        files.clear();
        scanLog.clear();
        active = [] { return Scenario{8, 8, 0}; };
        GameList loader;
        check(loader.load() == 8, "missing backlog entries");
        active = {};
        loader.setPaused(true);
        loader.pollEvents();
        check(loader.readyTitleCount() == 0 && GuiImageData::live == 0, "created textures while paused");
        loader.setPaused(false);
        for (int expected : {3, 6, 8}) {
            loader.pollEvents();
            check(GuiImageData::live == expected, "texture frame budget violated");
            check(loader.readyTitleCount() == (expected == 8 ? 8u : 0u), "ready marker out of sequence");
        }
        auto items = loader.snapshot();
        check(items.size() == 8 && items[0] == loader.getGameInfo(gameId(0)), "unstable snapshot address");
        items.clear();
        check(loader.size() == 8, "snapshot exposed mutable membership");
    }

    void verifyDamagedIconCache() {
        ms = counts = icons = 0;
        files.clear();
        scanLog.clear();
        active = [] { return Scenario{4, 4, 0}; };
        {
            GameList initial;
            check(initial.load() == 4, "missing cache fixture");
        }
        auto &data = files.at(ICON_CACHE_FILE);
        // Header, then a 12-byte ID/length and 22-byte one-pixel TGA per title.
        constexpr size_t first = 4 + 12, stride = 12 + 22;
        check(data.size() == 4 + 4 * stride, "unexpected fixture layout");
        const auto valid = data;
        {
            auto warm = loadIconCache();
            check(warm.size() == 4, "complete warm cache");
            auto survivor = warm.at(gameId(0));
            check(warm.at(gameId(3)).data() == survivor.data() + 3 * stride, "warm icons should share the cache allocation");
            warm.clear();
            check(survivor.size() == 22 && survivor.matches(Bytes(data.begin() + first, data.begin() + first + 22)), "last queued event must retain the cache bytes");
            check(!survivor.matches(Bytes(21, 0)), "different icon length");
            const auto moved = std::move(survivor);
            check(moved.size() == 22 && !survivor && !survivor.size() && !survivor.matches(Bytes(22, 0)), "moved view retained a dangling size");
        }
        data[first + 2] = 10;          // RLE is never used in sanitized entries
        data[first + stride + 13] = 8; // declared width exceeds both cache and TGA limits
        data[first + 2 * stride + 18] = 73; // changed on disk before the refresh
        data.pop_back(); // truncated final record
        auto recovered = loadIconCache();
        check(recovered.size() == 1 && recovered.count(gameId(2)), "invalid icon reached the decoder or hid a later valid icon");
        ms = counts = icons = 0;
        GameList loader;
        check(loader.load() == 4, "corrupt cache lost menu titles");
        active = {};
        check(data == valid, "damaged icon cache did not recover");
        // The worker has already replaced the valid-but-stale cached image
        // and shut down. The queued image must still own its original bytes.
        loader.pollEvents();
        loader.pollEvents();
        check(loader.readyTitleCount() == 4 && GuiImageData::live == 4, "failed to render recovered icons");
        check(!loader.getGameInfo(0) && !loader.getGameInfo(gameId(4)), "unknown title returned from index");

        IconCache oversized;
        const IconBytes image(Bytes(18 + 1024 * 1024 * 4));
        for (int i = 0; i < 16; ++i) oversized.emplace(gameId(i), image);
        writes.clear();
        saveIconCache(oversized);
        check(writes.empty() && data == valid, "unreadable oversized file replaced the existing cache");
    }

    // Simulate the uncompressed BGRA output of sanitizeTga. Each pixel
    // records its source coordinates so we can verify in-place resampling.
    Bytes testIcon(unsigned w, unsigned h) {
        Bytes bytes(18 + 4 * w * h);
        bytes[2] = 2;
        bytes[12] = w;
        bytes[13] = w >> 8;
        bytes[14] = h;
        bytes[15] = h >> 8;
        bytes[16] = 32;
        bytes[17] = 0x38;
        for (unsigned i = 0; i < w * h; ++i) {
            bytes[18 + i * 4] = i % w;
            bytes[19 + i * 4] = i / w;
            bytes[20 + i * 4] = i >> 16;
            bytes[21 + i * 4] = 255 - (i % 256);
        }
        return bytes;
    }

    void verifyOversizedIcons() {
        ms = counts = icons = 0;
        files.clear();
        scanLog.clear();
        for (auto [w, h] : {std::pair{1u, 1024u}, {1024, 1}, {128, 128}, {129, 127}, {1024, 1024}}) {
            customIcon = testIcon(w, h);
            Bytes normalized;
            check(readTitleIcon(gameId(0), "/meta", normalized), "custom title icon failed");
            const auto width = std::max(1u, 128 * w / std::max(w, h));
            const auto height = std::max(1u, 128 * h / std::max(w, h));
            check(validCachedIcon(normalized.data(), normalized.size()), "resampled icon invalid");
            check(normalized[12] == width && normalized[14] == height && normalized[17] == 0x38, "icon dimensions or origin changed");
            check(normalized.capacity() <= 18 + 128 * 128 * 4, "small icon retained oversized backing storage");
            for (unsigned y = 0; y < height; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    const auto sx = static_cast<unsigned>((x + .5) * w / width);
                    const auto sy = static_cast<unsigned>((y + .5) * h / height);
                    check(!std::memcmp(&normalized[18 + 4 * (y * width + x)], &customIcon[18 + 4 * (sy * w + sx)], 4), "source pixel or alpha corrupted");
                }
            }
            // A previous release may have stored full-sized artwork. Parsing
            // must still advance by its original length to locate the next ID.
            const auto next = testIcon(1, 1);
            saveIconCache({{gameId(0), IconBytes(customIcon)}, {gameId(1), IconBytes(next)}});
            const auto warm = loadIconCache();
            check(warm.at(gameId(0)).matches(normalized) && warm.at(gameId(1)).matches(next), "legacy cache lost or shifted icons");
        }
        files.clear();
        active = [] { return Scenario{2, 2, 0}; };
        for (int pass = 0; pass < 2; ++pass) {
            ms = counts = 0;
            writes.clear();
            GameList loader;
            check(loader.load() == 2, "missing custom title");
            loader.pollEvents();
            check(GuiImageData::live == 2 && loader.readyTitleCount() == 2, "custom artwork backlog stalled");
            check(files.at(ICON_CACHE_FILE).size() == 4 + 2 * (12 + 18 + 128 * 128 * 4), "oversized icons persisted");
            if (pass) check(writes.empty(), "same artwork rewrote cache");
        }
        active = {};
        customIcon.clear();
        check(!GuiImageData::live, "custom artwork leaked");
    }

    void verifyCacheBounds() {
        files.clear();
        auto &data = files[NAME_CACHE_FILE];
        const auto id = titleIdText(gameId(0));
        std::string records = id + "\tLegacy\tFull name\r\n" +
            "000500001000000G\tbad id\tbad\n" +
            id + "\t\tblank\n" + id + "\t" + std::string(sizeof(ACPMetaXml::shortname_en) + 1, 'X') + "\ttoo long\n" +
            id + "\tEmbedded" + '\0' + "NUL\tbad\n" + id + "\tShort\t" + std::string(sizeof(ACPMetaXml::longname_en) + 1, 'Y') + "\n" +
            id + "\tShort\tFull\t" + std::string(MAX_PRODUCT + 1, 'Z') + "\n" +
            std::string(MAX_NAME_RECORD * 2, 'X') + "\n" + titleIdText(gameId(1)) + "\tNext\tLong\tProduct";
        data.assign(records.begin(), records.end());
        auto names = loadNameCache();
        check(names.size() == 2 && names.at(gameId(0)).name == "Legacy" && names.at(gameId(0)).longName == "Full name" &&
              names.at(gameId(1)).productCode == "Product", "invalid record poisoned nearby valid names");
        data.resize(MAX_NAME_BYTES + 1);
        check(loadNameCache().empty(), "oversized name cache loaded");
        data.clear();

        const IconBytes pixel(testIcon(1, 1));
        IconCache icons;
        names.clear();
        for (size_t i = 0; i < MAX_CACHE_RECORDS; ++i) {
            names[gameId(i)].name = "Test";
            icons[gameId(i)] = pixel;
        }
        saveNameCache(names);
        saveIconCache(icons);
        const auto extra = titleIdText(gameId(MAX_CACHE_RECORDS)) + "\tExtra\t\n";
        data.insert(data.end(), extra.begin(), extra.end());
        auto &file = files.at(ICON_CACHE_FILE);
        auto additional = Bytes(file.begin() + 4, file.begin() + 4 + 12 + pixel.size());
        additional[0] ^= 1;
        file.insert(file.end(), additional.begin(), additional.end());
        check(loadNameCache().size() == MAX_CACHE_RECORDS && loadIconCache().size() == MAX_CACHE_RECORDS, "too many tiny cache entries loaded");
        writes.clear();
        names[gameId(MAX_CACHE_RECORDS)].name = "Extra";
        icons[gameId(MAX_CACHE_RECORDS)] = pixel;
        saveNameCache(names);
        saveIconCache(icons);
        check(writes.empty(), "unreadable cache replaced the existing file");
    }

    void verifyScanErrors() {
        using Error = UsbStatus::Error;
        ms = counts = lists = 0;
        badOpen = badCount = badList = 1;
        active = [] { return Scenario{0, 1000000, 0}; };
        UsbStatus status{};
        status.volume = UsbStatus::Volume::Mount;
        std::strcpy(status.mountPath.data(), "/vol/storage_usb02");
        std::vector<MCPTitleListType> rows;
        check(readSnapshot(rows, status) == Error::Open, "MCP open failure");
        check(status.volume == UsbStatus::Volume::Unknown && !status.mountPath[0], "MCP open failure retained old mount");
        check(readSnapshot(rows, status) == Error::Count, "MCP count failure");
        check(readSnapshot(rows, status) == Error::InvalidCount && rows.empty() && !lists, "oversize MCP allocation");
        active = [] { return Scenario{0, 0, 0}; };
        check(readSnapshot(rows, status) == Error::List && !opens, "MCP list failure or leaked session");
        active = {};
    }

    void verifyUsbStatus() {
        using Volume = UsbStatus::Volume;
        MCPDevice internal{}, usb{}, mounted{};
        std::strcpy(internal.type, "mlc");
        std::strcpy(internal.path, "/vol/storage_mlc01");
        std::strcpy(usb.type, "usb");
        mounted = usb;
        std::strcpy(mounted.path, "/vol/storage_usb01");
        UsbStatus::MountPath mount{};
        MCPDevice second = usb;
        std::strcpy(second.path, "/vol/storage_usb02");
        devices = {internal, second, usb, second};
        check(usbVolume(5, mount) == Volume::Mount && std::string(mount.data()) == second.path, "wrong or missing second USB path");
        devices = {mounted, second};
        check(usbVolume(5, mount) == Volume::Mount && !mount[0], "multiple mounts returned guessed capacity path");
        for (const auto path : {"/vol/storage_usb", "/vol/storage_usb0x", "/vol/storage_usb1/.."}) {
            devices = {usb};
            std::strcpy(devices[0].path, path);
            check(usbVolume(5, mount) == Volume::Device && !mount[0], "malformed USB path used as mount");
        }
        // Empty, truncated and overreported device lists cannot prove absence.
        devices.clear();
        check(usbVolume(5, mount) == Volume::Unknown, "empty device list");
        devices.assign(16, internal);
        check(usbVolume(5, mount) == Volume::Unknown, "truncated device list");
        devices.front() = second;
        check(usbVolume(5, mount) == Volume::Mount && !mount[0], "full device list assumed unique mount");
        devices.push_back(mounted);
        check(usbVolume(5, mount) == Volume::Unknown, "invalid device count");
        devices = {mounted};
        std::memset(devices[0].path + 18, '0', sizeof(mounted.path) - 18);
        check(usbVolume(5, mount) == Volume::Device, "unterminated path treated as mounted");

        ms = counts = deviceCalls = 0;
        files.clear();
        scanLog.clear();
        devices = {internal};
        Scenario scenario{7, 7, 0};
        active = [&] { return scenario; };
        GameList list;
        check(list.usbStatus().summary() == "Checking USB", "expected initial USB probe");
        std::vector<UsbStatus> states;
        step = [&] {
            list.pollEvents();
            const auto status = list.usbStatus();
            if (status.scans == states.size()) return;
            states.push_back(status);
            switch (status.scans) {
                case 1:
                    devices = {internal, usb};
                    break;
                case 2:
                    devices  = {internal, mounted};
                    scenario = {7, 9, 0}; // only an update and DLC are on USB
                    break;
                case 3:
                    scenario = {9, 13, 0, true}; // one game on both devices
                    break;
                case 4:
                    badList = 1;
                    break;
                case 5:
                    deviceError = -1;
                    scenario    = {8, 8, 0};
                    break;
                case 6:
                    deviceError = 0;
                    devices     = {internal};
                    scenario    = {7, 7, 0};
                    break;
            }
        };
        check(list.load() == 9, "USB diagnostics changed menu membership");
        step();
        step   = {};
        active = {};
        devices.clear();
        check(states.size() == 11 && deviceCalls == 11, "extra or missing device probes");
        check(states[0].volume == Volume::NotListed && states[0].summary() == "Checking USB", "premature USB absence");
        check(states[1].volume == Volume::Device && states[1].summary() == "USB device listed", "USB device without mount");
        check(states[2].volume == Volume::Mount && states[2].hasUsbRecords && !states[2].latestGames, "update/DLC counted as games");
        check(std::string(states[2].mountPath.data()) == mounted.path && !states[5].mountPath[0], "snapshot retained incorrect USB path");
        check(states[2].firstGameMs < 0 && states[2].scanDetails().find("elapsed") != std::string::npos, "data alone set USB game timing");
        check(states[3].latestGames == 3 && states[3].seenGames == 3, "USB duplicate suppressed by grid");
        check(states[3].durationMs == 2 && states[3].firstGameMs == states[3].elapsedMs && states[3].elapsedMs >= 8000, "incorrect first USB timing");
        check(states[4].scanFailed() && states[4].latestGames == 3 && states[4].seenGames == 3, "failed scan lost USB counts");
        check(states[4].summary().find("failed") != std::string::npos, "failed scan looked successful");
        check(states[4].scanDetails() == "Title list failed · 2 ms", "failed scan missing cause or timing");
        check(!states[5].scanFailed() && states[5].volume == Volume::Unknown && states[5].latestGames == 1, "failed device query suppressed valid titles");
        check(states[5].summary() == "USB 1 listed · 3 seen", "incomplete list hid earlier games");
        const auto last = states.back();
        check(last.firstGameMs == states[3].firstGameMs && last.scanDetails().find("first USB game") != std::string::npos, "scan timing lost on recovery");
        check(last.finished && last.successfulScans == 10 && last.latestGames == 0 && last.seenGames == 3, "incorrect USB history");
        check(last.summary() == "USB 0 listed · 3 seen" && !last.hasUsbRecords, "late empty list discarded history");
        check(list.size() == 9 && loadNameCache().size() == 9 && loadIconCache().size() == 9, "late empty list evicted live entries");
    }

    // Interrupt a batch at 2s. The grid must keep previously discovered IDs
    // and cached icons, but no new reads may target a missing USB path. A
    // partial title list and the same IDs on usb02 do not revive usb01.
    void verifyUsbMetadataReads() {
        files.clear();
        for (bool warm : {false, true}) {
            ms = counts = lists = acps = icons = 0;
            scanLog.clear();
            writes.clear();
            active = [] {
                usbDevice = counts == 4 ? "usb02" : "usb01";
                return counts == 3 ? Scenario{9, 9, 0} : Scenario{24, 24, 0};
            };
            GameList loader;
            std::map<unsigned, int> namesRead, iconsRead;
            int previousNames = 0, previousIcons = 0;
            step = [&] {
                if (counts == 2 && lists == 1) badList = 1;
                loader.pollEvents();
                const auto status = loader.usbStatus();
                namesRead[status.scans] += acps - previousNames;
                iconsRead[status.scans] += icons - previousIcons;
                previousNames = acps;
                previousIcons = icons;
                if (status.scans >= 2 && status.scans <= 4) {
                    check(loader.size() == 24, "USB interruption evicted menu tiles");
                    if (warm) check(GuiImageData::live == 24, "cached USB icons lost");
                    else check(loader.readyTitleCount() < 24, "initial details marker overtook deferred USB reads");
                }
            };
            check(loader.load() == 24, "missing titles after USB revalidation");
            step = {};
            active = {};
            loader.pollEvents();
            check(namesRead[1] > 7 && namesRead[1] < 24, "fixture did not interrupt USB reads");
            check(namesRead[2] == 0 && iconsRead[2] == (warm ? 7 : 0), "failed MCP scan accessed USB metadata or blocked internal refresh");
            check(namesRead[3] == 0 && iconsRead[3] == (warm ? 2 : 0), "partial snapshot read a missing USB title");
            check(namesRead[4] == 0 && iconsRead[4] == 0, "remapped USB title accessed its stale path");
            check(namesRead[5] > 0 && iconsRead[5] > 0, "restored USB scan did not resume pending reads");
            check(acps == 24 && icons == 24 && GuiImageData::live == 24, "USB recovery lost or duplicated metadata reads");
            check(loader.readyTitleCount() == 24, "USB recovery never published initial details");
            check(loader.usbStatus().scans == 11 && badList == 0 && !opens, "unexpected retries or leaked handle");
            if (warm) check(writes.empty(), "temporary USB loss rewrote warm caches");
        }
        puts("USB metadata PASS: failed scan, partial list, changed path, reconnect and cached tiles");
    }

    // MCP keeps reporting a healthy mount and all 174 USB games, even after
    // the filesystem signals a media error. Fail just one read so any retry
    // would succeed and hide the problem if we only checked the final grid.
    void verifyUsbMediaFailure() {
        devices.resize(1);
        std::strcpy(devices[0].type, "usb");
        std::strcpy(devices[0].path, "/vol/storage_usb01");
        active = [] { return Scenario{181, 181, 0}; };
        auto boot = [](bool warm, bool media) {
            ms = counts = lists = acps = icons = 0;
            scanLog.clear();
            writes.clear();
            if (!warm) files.clear();
            GameList loader;
            // Queue all seven internal titles after the fault on a cold start.
            std::vector<uint64_t> order;
            for (int i = 0; i < 181; ++i) order.push_back(gameId((i + 7) % 181));
            loader.setDisplayOrder(order);
            int usbIcons = 0, namesAfterFault = 0;
            iconFault = [&](const char *path) {
                if (std::strstr(path, "/vol/storage_usb")) {
                    if (++usbIcons == 6) return media ? IconFault::Media : IconFault::Missing;
                    if (!media && usbIcons == 7) return IconFault::Malformed;
                }
                return IconFault::None;
            };
            customizeMetadata = [&](ACPMetaXml &meta) {
                if (media && usbIcons >= 6 && meta.title_id >= gameId(7)) ++namesAfterFault;
            };
            int64_t readyAt = -1;
            step = [&] {
                loader.pollEvents();
                if (readyAt < 0 && loader.readyTitleCount() == 181) readyAt = ms;
            };
            check(loader.load() == 181, "media error changed title membership");
            step = {};
            iconFault = {};
            customizeMetadata = {};
            const auto status = loader.usbStatus();
            check(status.successfulScans == 11 && status.latestGames == 174 && !opens, "MCP fixture lost USB games");
            check(status.mediaError == media, "incorrect USB media error status");
            if (media) {
                check(usbIcons == 6 && !namesAfterFault, "USB reads after media error: icons=" +
                      std::to_string(usbIcons - 6) + " names=" + std::to_string(namesAfterFault));
                check(readyAt >= 0 && readyAt < 8000, "placeholders waited for the final scan");
            } else {
                check(usbIcons >= 174, "ordinary icon error or previous session blocked USB reads");
            }
            for (auto *item : loader.snapshot()) {
                if (!media || warm || !isUsbTitle(*item)) {
                    check(item->imageData && item->name == gameName(item->titleId), "lost usable metadata");
                }
            }
            check(GuiImageData::live == (media && !warm ? 12 : 181), "incorrect placeholder count");
            if (warm) check(writes.empty(), "USB error rewrote valid caches");
        };
        for (bool warm : {false, true}) {
            boot(warm, true);
            boot(warm, false); // a new session recovers and seeds the warm cache
        }
        // Leave games deferred after a partial scan. A media error on a
        // still-listed game should release the whole batch without waiting
        // for the deferred paths to return at the end of discovery.
        ms = counts = lists = acps = icons = 0;
        scanLog.clear();
        files.clear();
        writes.clear();
        active = [] { return counts == 1 ? Scenario{24, 24, 0} : Scenario{9, 9, 0}; };
        GameList partial;
        std::vector<uint64_t> order;
        for (int i = 0; i < 24; ++i) order.push_back(gameId((i + 9) % 24));
        partial.setDisplayOrder(order);
        int failed = 0;
        iconFault = [&](const char *path) {
            if (counts > 1 && std::strstr(path, "/vol/storage_usb")) {
                ++failed;
                return IconFault::Media;
            }
            return IconFault::None;
        };
        int64_t readyAt = -1;
        step = [&] {
            partial.pollEvents();
            if (readyAt < 0 && partial.readyTitleCount() == 24) readyAt = ms;
        };
        check(partial.load() == 24 && failed == 1, "unexpected partial-scan media reads");
        check(readyAt >= 2000 && readyAt < 8000, "media error left older USB entries deferred");
        step = {};
        iconFault = {};
        active = {};
        devices.clear();
        puts("USB media PASS: cold, warm, healthy and partial MCP, ordinary icon errors and session reset");
    }

    size_t observed = 0;
    Result run(const Boot &b) {
        Result result;
        ms     = 0;
        counts = lists = acps = icons = 0;
        scanLog.clear();
        writes.clear();
        badOpen = badCount = badList = b.failFirst ? 1 : 0;
        if (!b.seedCache) files.clear();
        const auto seed = files;
        active          = [&]() {
            if (b.regressAt >= 0 && ms >= b.regressAt && ms < b.recoverAt) return b.first;
            return ms < b.readyAt ? b.first : b.last;
        };
        GameList loader;
        gameInfo probe{};
        assert(!*storageLabel(probe));
        std::memcpy(probe.mcpInfo.indexedDevice, "usb", 3);
        assert(isUsbTitle(probe) && std::strcmp(storageLabel(probe), "USB") == 0);
        probe.titleId = sim::hbId(0);
        assert(!isUsbTitle(probe) && std::strcmp(storageLabel(probe), "SD") == 0);
        observed             = 0;
        loader.observeTitles = [](const MCPTitleListType *records, size_t count) {
            assert(opens == 0);
            assert((records || !count) && count == static_cast<size_t>(scanLog.back().second.raw));
            ++observed;
        };
        std::map<uint64_t, gameInfo *> pointers;
        std::vector<int> visible;
        auto observe = [&](GameList *list) {
            std::vector<uint64_t> order;
            std::set<uint64_t> seen;
            for (auto *item : list->snapshot()) {
                check(item != nullptr, "null item");
                check(seen.insert(item->titleId).second, "duplicate visible title ID");
                check(item->appType == MCP_APP_TYPE_GAME || item->appType == MCP_APP_TYPE_GAME_WII, "update/DLC leaked into menu");
                if (pointers.count(item->titleId)) check(pointers[item->titleId] == item, "pointer replaced");
                pointers[item->titleId] = item;
                order.push_back(item->titleId);
            }
            check(pointers.size() == seen.size(), "list unexpectedly shrank");
            if (visible.empty() || visible.back() != list->size()) visible.push_back(list->size());
            if (result.initial < 0) result.initial = list->size();
            if (result.firstFull < 0 && list->size() == b.last.menu) result.firstFull = ms;
            loader.setDisplayOrder(order);
        };
        loader.titleListChanged.fn = observe;
        loader.titleUpdated.fn     = [&](gameInfo *g) {
            check(loader.getGameInfo(g->titleId) == g, "stale pointer in metadata event");
        };
        bool paused        = false;
        int64_t renderedAt = -16;
        step               = [&]() {
            if (b.pause && ms >= 500 && !paused) {
                paused = true;
                loader.setPaused(true);
            }
            if (b.cancelAt >= 0 && ms >= b.cancelAt && result.stopAt < 0) {
                result.stopAt = ms;
                loader.stopLoading();
            }
            // No more than one poll per virtual 16 ms frame and at most a
            // few catch-up polls during an emulated 130 ms blocking ACP call.
            while (ms - renderedAt >= 16) {
                renderedAt += 16;
                loader.pollEvents();
            }
        };
        const int ret = loader.load();
        step          = {};
        active        = {};
        for (int i = 0; i < 400; ++i) loader.pollEvents();
        check(observed == scanLog.size(), "missing update snapshot");
        auto usb = loader.usbStatus();
        check(usb.successfulScans == observed, "USB status disagrees with successful MCP scans");
        check(usb.finished == (b.cancelAt < 0), "USB scan completion marker");
        if (b.label == "open-count-list-errors") {
            check(usb.scans == observed + 3 && !usb.scanFailed(), "failed USB scan did not recover");
        }
        result.count      = loader.size();
        result.elapsed    = ms;
        result.callCount  = lists;
        const auto cacheN = loadNameCache();
        const auto cacheI = loadIconCache();
        result.names      = cacheN.size();
        result.icons      = cacheI.size();
        if (b.seedCache) {
            for (const auto &[path, old] : seed) {
                auto now = files.find(path);
                if (now == files.end() || now->second.size() < old.size()) result.fullCachePreserved = false;
                for (const auto &[k, sz] : writes)
                    if (path == k && sz < old.size()) result.fullCachePreserved = false;
            }
        }
        std::cout << b.label << " events=";
        for (int n : visible) std::cout << n << ",";
        std::cout << " result=" << result.count << " return=" << ret
                  << " firstFullMs=" << result.firstFull << " cache=" << result.names << "/" << result.icons
                  << " cacheShrank=" << (!result.fullCachePreserved)
                  << " lists=" << lists << " counts=" << counts << " ACP=" << acps << " icons=" << icons << " ms=" << ms << std::endl;
        check(opens == 0, "MCP handle left open");
        if (b.cancelAt < 0) {
            check(pointers.size() == size_t(loader.size()), "menu update event incomplete");
            check(loader.readyTitleCount() == size_t(loader.size()), "not all titles declared ready after processing");
            check(ret == loader.size(), "load() returned stale initial count");
            for (auto *item : loader.snapshot()) {
                check(item->name == gameName(item->titleId), "missing title name");
                check(item->imageData != nullptr, "missing icon");
                check(cacheN.count(item->titleId) && cacheI.count(item->titleId), "missing entry in generated cache");
            }
            if (loader.size() != 0) {
                auto *pick = loader.getGameInfo(gameId(2));
                check(pick && pick->gamePath.find("mlc01") != std::string::npos, "first duplicate changed path");
            }
        }
        return result;
    }
    void verify(const Boot &boot) {
        auto r = run(boot);
        check(GuiImageData::live == 0, "image leak");
        if (boot.cancelAt >= 0) {
            check(r.stopAt >= 0 && r.elapsed - r.stopAt <= 175 && r.stopAt - boot.cancelAt <= 175, "loader did not stop promptly");
            return;
        }
        check(r.count == boot.last.menu, "incomplete enumeration");
        check(r.names == r.count && r.icons == r.count, "cache size mismatch");
        check(r.fullCachePreserved, "warm cache truncated");
        check(r.count == 0 || r.firstFull >= 0, "missing GUI notification");
        if (boot.label == "warm-issue-4" || boot.label == "cold-issue-4") {
            check(r.initial == 340, "expected a visible first snapshot of 340");
            check(r.firstFull >= 4000 && r.firstFull <= 9000, "new titles delayed behind full background refresh");
        }
        check(r.callCount <= 12, "unexpected polling burst");
    }
} // namespace

int main() {
    Scenario shortLog{340, 380, 16};
    Scenario fullLog{409, 508, 16};
    try {
        verifyPagePriority();
        verifyFocusChurn();
        verifyRenderBacklog();
        verifyDamagedIconCache();
        verifyChunkedCache();
        verifyOversizedIcons();
        verifyCacheBounds();
        verifyScanErrors();
        verifyUsbStatus();
        verifyUsbMetadataReads();
        verifyUsbMediaFailure();
        verify({"seed", fullLog, fullLog, 0});
        Boot warm{"warm-issue-4", shortLog, fullLog, 4000, -1, false, true};
        verify(warm);
        check(sim::writes.empty(), "unchanged warm boot wrote cache data");
        auto partial = run({"persistent-partial", shortLog, shortLog, 0, -1, false, true});
        check(partial.count == 340 && partial.names == 409 && partial.icons == 409 && partial.fullCachePreserved, "partial boot must retain full caches but hide unavailable titles");
        sim::filesAvailableAt = 14000;
        verify({"metadata-not-ready", {20, 30, 0}, {20, 30, 0}});
        sim::filesAvailableAt = 0;
        verify({"cold-issue-4", shortLog, fullLog});
        verify({"same-count", {200, 508, 16}, fullLog});
        verify({"empty-then-full", {0, 0, 0}, fullLog});
        verify({"open-count-list-errors", {0, 0, 0}, fullLog, 4000, -1, true});
        verify({"duplicated-device-id", {7, 15, 0}, {181, 243, 0, true}});
        verify({"boundary-301", {300, 341, 0}, {301, 342, 0}});
        verify({"317-games", {7, 15, 0}, {317, 382, 0, true}});
        verify({"700-games", {7, 15, 0}, {700, 821, 0, true}});
        verify({"1025-games", {7, 15, 0}, {1025, 1250, 16, true}});
        verify({"retry-at-90s", {7, 15, 0}, {43, 61, 0}, 90000});
        verify({"last-probe", {7, 15, 0}, {315, 374, 0}, 179999});
        verify({"temporary-regression", {7, 15, 0}, {65, 74, 0}, 0, -1, false, false, false, 2000, 60000});
        verify({"empty-forever", {0, 0, 0}, {0, 0, 0}, 0});
        verify({"no-usb", {7, 15, 0}, {7, 15, 0}, 0});
        verify({"cancel-while-loading", shortLog, fullLog, 4000, 600});
        verify({"cancel-while-paused", shortLog, fullLog, 4000, 1200, false, false, true});
        verify({"cancel-during-poll-wait", {3, 3, 0}, fullLog, 4000, 1100});
        std::cout << "PASS" << std::endl;
    } catch (const std::exception &e) {
        std::cerr << "FAILED: " << e.what() << std::endl;
        return 1;
    }
}
