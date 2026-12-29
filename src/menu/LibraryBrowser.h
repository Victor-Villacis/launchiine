#pragma once
#include "game/GameSources.h"
#include "game/LibraryWorker.h"
#include "game/OfflineLibrary.h"
#include "game/Wishlist.h"
#include <atomic>
#include <functional>

class MainWindow;

// Own the catalog for this menu process. Only the worker parses, rebinds or
// ranks the snapshot. The render thread owns UI and binds each edit to the current account.
class LibraryBrowser {
public:
    explicit LibraryBrowser(MainWindow &parent) : window(parent) {}
    ~LibraryBrowser() { stop(); }
    void open(std::string text, bool browse = false, size_t focus = 0);
    void poll();
    void stop();
    void cancelView() {
        cancelScan.store(true, std::memory_order_relaxed);
        finished = {};
        cover.clear();
    }
    bool needsReset() const { return failed; }

private:
    friend class EmulatorBrowser;
    friend class MainWindow;
#ifdef LAUNCHIINE_CEMU_LIBRARY
    friend class CemuStress;
#endif
    using Scope  = OfflineLibrary::Scope;
    using Facet  = OfflineLibrary::Facet;
    using Action = std::function<void()>;
    void run(const std::string &label, Action job, Action done, bool saving = false);
    void folders(size_t focus);
    void installed(size_t slot, size_t focus = 0);
    void scopes();
    void select(Scope scope, bool wishlistOnly = false);
    void search();
    void page(size_t position = 0);
    void refine(size_t position);
    void facets(size_t position);
    void choose(Facet field, size_t position, size_t begin = 0, size_t end = 0);
    void players(size_t position);
    void jump(size_t position, size_t begin, size_t end);
    void details(size_t position);
    void package(size_t position);
    void saveWish(size_t position, const std::string &key);
    void poster(size_t position, std::string key);
    void location(const std::string &path, Action back, size_t first = 0);
    void message(const std::string &text, Action back);
    void edit(size_t position);
    MainWindow &window;
    OfflineLibrary::Index index;
    GameSources::Library groups;
    OfflineLibrary::Query query;
    Wishlist::Store wishlist;
    std::vector<uint32_t> matches;
    size_t liveCount = 0;
    bool loaded = false, writable = false;
    bool failed = false, scanning = false;
    std::atomic<bool> cancelScan{false};
    LibraryWorker worker;
    Action finished;
    std::string cover;
    uint32_t coverGeneration = 0;
};
