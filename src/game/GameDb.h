#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

/**
 * Game information from GameTDB (https://www.gametdb.com) for the TV view: official
 * description, publisher, year, genre, players and the cover.
 *
 * A worker thread downloads the Wii U database for missing games (wiiutdb.zip, in the console language)
 * and the Wii database with GameCube and WiiWare games (wiitdb.zip, for injects), keeps only
 * the installed games in sd:/wiiu/launchiine/gamedb8.txt and downloads covers on
 * demand to sd:/wiiu/launchiine/covers/<catalog-ID>.lcv (decoded and scaled once to raw RGB565, so
 * showing a cover is a plain copy). Archives wiiutdb.zip and wiitdb.zip copied to
 * sd:/wiiu/launchiine/ by hand are preferred when present.
 */
namespace GameDb {
    struct Info {
        std::string title;
        std::string synopsis;
        std::string developer;
        std::string publisher;
        std::string year;
        std::string genre;
        std::string players;
        std::string tdbId; // GameTDB's id: eShop games only have 4 characters ("BMTE")
    };

    //! "WUP-P-AMKE/0001" -> "AMKE01", empty when the product code has no GameTDB id
    std::string idFromProductCode(const std::string &productCode);

    //! Submit the latest complete snapshot: (key, name). The key is the GameTDB id from the
    //! product code (or any unique key); games not found by it are looked up by name, in the
    //! Wii U and then in the Wii / GameCube database (injects). Render thread only.
    void submit(const std::vector<std::pair<std::string, std::string>> &games, bool force = false);
    // Explicit cover preview also works on a console with no installed games.
    void startCoverWorker();
    bool busy();
    bool lookupIncomplete();
    bool hasInfo(const std::string &id);

    // Local session counters only. A request includes a catalog or artwork transfer.
    // Expected cover 404s and cancelled transfers do not count as failures.
    struct Metrics {
        uint32_t memoryHits, diskHits, downloads, requests, failures;
    };
    Metrics metrics();

    // Signal cancellation before waiting on any other launch worker.
    void requestStop();

    //! Asks the worker to stop and waits for it.
    void stop();

    //! false while the info is unknown (not downloaded yet / not in the database)
    bool get(const std::string &id, Info &out);

    //! decoded cover: RGB565 pixels, ready to be copied into a texture
    struct Cover {
        uint16_t width  = 0;
        uint16_t height = 0;
        std::vector<uint16_t> pixels;
    };

    std::shared_ptr<Cover> localPoster(const std::string &key);

    enum class CoverState { Pending,
                            Ready,
                            None };
    //! Ready: the cover is in memory. Pending: the worker loads it (from the SD card or
    //! GameTDB), ask again in the next frames. None: the game has no cover. Render thread.
    CoverState getCover(const std::string &id, std::shared_ptr<const Cover> &out);

    //! Read a cached cover without scheduling work or changing the selection.
    std::shared_ptr<const Cover> peekCover(const std::string &id);

    //! Loads these covers into memory in the background (the pages around the selection),
    //! so they show up instantly. Replaces the previous list.
    void prefetchCovers(const std::vector<std::string> &ids);

    //! changes whenever new info or a new cover arrived
    uint32_t generation();
} // namespace GameDb
