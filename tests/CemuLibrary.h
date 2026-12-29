#pragma once
#include "menu/EmulatorBrowser.h"
#include "menu/LibraryBrowser.h"
#include <cstdio>
#include <iterator>
#include <vector>

// Test-only, deliberately limited to a disposable Cemu profile. Use dialog
// commands instead of an emulated keyboard or a game launch request.
class CemuStress {
    unsigned stage = 0, frame = 0, wait = 0;
    bool done       = false;
    uint64_t focus  = 0;
    OSTime previous = 0;
    std::vector<uint64_t> gridOrder;
    uint64_t firstInstalled = 0;
    size_t fileFocus        = 0;
    void check(bool ok, const char *reason) {
        if (ok || done) return;
        DEBUG_FUNCTION_LINE("Universal test FAIL stage=%u reason=%s", stage, reason);
        done = true;
    }
    void select(MainWindow &w, const std::string &prefix) {
        if (done) return;
        for (size_t i = 0; i < w.menuActions.size(); ++i) {
            if (w.menuActions.label(i).rfind(prefix, 0) == 0) {
                w.OnListMenuChosen(w.listMenu, i);
                return;
            }
        }
        check(false, "option");
    }

    // Select a bound tile, never the adjacent game or a launch command.
    size_t chooseTile(MainWindow &w, const std::string &title) {
        const auto &page = *w.menuActions.shelf;
        for (size_t i = 0; i < page.tiles.size(); ++i) {
            if (page.tiles[i].label != title) continue;
            check(page.tiles[i].kind != Shelf::Kind::Installed && !page.tiles[i].liveId && w.menuActions.label(i) == title, "tile action");
            const auto position = page.first() + i;
            if (!done) w.OnListMenuChosen(w.listMenu, i);
            return position;
        }
        check(false, "missing tile");
        return 0;
    }

    void shelves(MainWindow &w) {
        static constexpr const char *screens[] = {
                "grid", "sources", "installed", "installed-next", "sources-other", "systems", "nes",
                "details", "poster", "details-back", "nes-back", "systems-back", "sources-sd", "grid-back"};
        if (stage - 30 >= std::size(screens)) return check(false, "unknown shelf screen");
        const auto page = w.menuActions.shelf;
        if (!frame) DEBUG_FUNCTION_LINE("Shelf screen=%s total=%u focus=%u", screens[stage - 30], page ? unsigned(page->total) : 0, page ? unsigned(page->focus) : 0);
        if (++frame < 45) return;
        frame = wait = 0;
        check(w.libraryGrid && w.libraryGrid->getSelectedGame() == focus && !w.launchInProgress, "grid focus during shelves");
        if (stage != 30 && stage != 43) check(w.listMenu, "shelf dialog");
        if ((stage >= 31 && stage <= 36) || (stage >= 40 && stage <= 42)) {
            check(page && page->drawn && page->focus < page->total && page->tiles.size() == page->end() - page->first() &&
                          page->tiles.size() == w.menuActions.size(),
                  "visible shelf");
        }
        if (done) return;
        // The 1,000-title fixture fills all 10,000 TSV slots and omits Native.nes.
        const char *file = w.browser->liveCount == 1000 ? "Example" : "Native";
        switch (stage) {
            case 30:
                check(w.gridInteractive() && !w.libraryGrid->isSearching(), "grid before shelves");
                gridOrder = w.libraryGrid->getDisplayOrder();
                if (!done) w.openGameFolders();
                break;
            case 31: {
                const char *root[] = {"Wii U", "eShop", "Virtual Console", "SD emulators", "Wii", "Apps", "Other", "Refresh"};
                check(page->total == ShelfLayout::PAGE, "source count");
                if (done) return;
                for (size_t i = 0; i < ShelfLayout::PAGE; ++i) check(page->tiles[i].label == root[i], "source order");
                if (!done) chooseTile(w, "Other");
                break;
            }
            case 32:
                firstInstalled = page->tiles.front().liveId;
                check(firstInstalled && page->total > ShelfLayout::PAGE && page->focus == 0, "installed shelf");
                if (!done) w.moveShelf(ShelfLayout::Move::NextPage);
                break;
            case 33:
                check(page->focus == ShelfLayout::PAGE && page->tiles.front().liveId && page->tiles.front().liveId != firstInstalled, "page turn");
                if (!done) w.OnListMenuCancelled(w.listMenu);
                break;
            case 34:
                check(page->focus == 6 && page->tiles[page->local()].label == "Other", "installed back");
                if (!done) chooseTile(w, "SD emulators");
                break;
            case 35:
                chooseTile(w, "NES");
                break;
            case 36:
                fileFocus = chooseTile(w, file);
                break;
            case 37:
                check(!page && w.menuActions.detail.find("NES") == 0, "NES file detail");
                select(w, "Game information");
                break;
            case 38:
                check(w.listMenu->hasCover() && w.menuActions.hint.find("File size") == 0, "NES file preflight");
                if (!done) w.OnListMenuCancelled(w.listMenu);
                break;
            case 39:
                check(!page && w.menuActions.detail.find("NES") == 0, "NES detail back");
                if (!done) w.OnListMenuCancelled(w.listMenu);
                break;
            case 40:
                check(page->focus == fileFocus && page->tiles[page->local()].label == file, "file focus");
                if (!done) w.OnListMenuCancelled(w.listMenu);
                break;
            case 41:
                check(page->tiles[page->local()].label == "NES", "system focus");
                if (!done) w.OnListMenuCancelled(w.listMenu);
                break;
            case 42:
                check(page->focus == 3 && page->tiles[page->local()].label == "SD emulators", "source focus");
                if (!done) w.OnListMenuCancelled(w.listMenu);
                break;
            case 43: {
                const auto stats = w.frameIntervals.snapshot(), cpu = w.frameMetrics.snapshot();
                DEBUG_FUNCTION_LINE("Shelf frames count=%u fps_x10=%u p95_us=%u peak_us=%u cpu_p95_us=%u", stats.count, stats.fpsTenths(), stats.p95Us, stats.peakUs, cpu.p95Us);
                check(w.gridInteractive() && !w.listMenu && !w.libraryGrid->isSearching() &&
                              w.libraryGrid->getDisplayOrder() == gridOrder,
                      "unchanged grid");
                if (!done) DEBUG_FUNCTION_LINE("Universal test PASS pages=2 detail=1 wishlist=2 query=3 package=1 poster=1 cancel=1 emulators=2 vc=1 profiles=1 plugins=1");
                done = true;
                break;
            }
        }
        ++stage;
    }

public:
    bool finished() const { return done; }
    void step(MainWindow &w) {
        if (done) return;
        const auto now = OSGetTime();
        if (previous && OSTicksToMilliseconds(now - previous) >= 50) {
            DEBUG_FUNCTION_LINE("Search interval next_stage=%u ms=%lld", stage, OSTicksToMilliseconds(now - previous));
        }
        previous = now;
        if (!stage) {
            if (!w.gridInteractive() || w.readyTitles() < 30 || w.readyTitles() != size_t(w.gameList.size())) return;
            // Only run in the generated wrapper and with explicit fixture opt-in.
            check(OSGetTitleID() == 0x00050000FB000001ULL, "wrong wrapper");
            auto *flag = std::fopen("fs:/vol/external01/wiiu/launchiine/cemu-library.test", "rb");
            check(flag != nullptr, "missing test opt-in");
            if (flag) std::fclose(flag);
            if (done) return;
            focus = w.libraryGrid->getSelectedGame();
            DEBUG_FUNCTION_LINE("Universal test begin");
            w.openQuickMenu(false);
            select(w, "Console library");
            ++stage;
            return;
        }
        if (!w.browser) return check(false, "browser");
        auto &b = *w.browser;
        if (b.worker.busy()) {
            if (++wait > 1800) check(false, "worker timeout");
            return;
        }
        if (stage >= 30) return shelves(w);
        if (++frame < 18) return;
        frame = 0;
        if (stage != 18) wait = 0;
        if (stage == 19) {
            check(!w.listMenu && !w.launchInProgress && b.loaded && !b.failed, "canceled result");
            if (!done) {
                b.scopes();
                select(w, "Emulator library");
                ++stage;
            }
            return;
        }
        check(w.listMenu && !w.launchInProgress, "dialog");
        if (done) return;
        switch (stage++) {
            case 1:
                check(b.loaded && b.writable && b.wishlist.keys().empty(), "fixture data");
                DEBUG_FUNCTION_LINE("Universal test loaded records=%u installers=%u live=%u", unsigned(b.index.size()), unsigned(b.index.installers()), unsigned(b.liveCount));
                select(w, "Installed games & apps");
                break;
            case 2:
                check(b.matches.size() == b.liveCount, "live results");
                w.OnListMenuCancelled(w.listMenu);
                select(w, "SD installers");
                break;
            case 3:
                check(b.matches.size() == b.index.installers() && b.matches.size() >= 6, "package results");
                select(w, "Next");
                break;
            case 4:
                select(w, "Previous");
                break;
            case 5:
                if (b.matches.empty()) return check(false, "empty");
                check(!b.index.at(b.matches.front()).liveId, "offline package");
                if (!done) w.OnListMenuChosen(w.listMenu, 1);
                break;
            case 6:
                for (const auto &label : w.menuActions.labels()) check(label != "Start", "offline launch");
                select(w, "Check ");
                break;
            case 7:
                check(w.menuActions.hint.find("Refresh") != std::string::npos, "absent package");
                select(w, "Package location");
                check(w.menuActions.detail.find("sd:/install/") == 0, "package folder");
                select(w, "Return");
                select(w, "Add to wishlist");
                break;
            case 8:
                check(b.wishlist.keys().size() == 1, "wishlist add");
                select(w, "Remove from wishlist");
                break;
            case 9:
                check(b.wishlist.keys().empty(), "wishlist remove");
                w.OnListMenuCancelled(w.listMenu);
                w.OnListMenuCancelled(w.listMenu);
                select(w, "All Games");
                break;
            case 10:
                check(b.matches.size() == b.index.size(), "catalog results");
                select(w, "Search and filters");
                break;
            case 11:
                select(w, "Filter results");
                break;
            case 12:
                select(w, "Publisher");
                break;
            case 13:
                check(w.menuActions.size() <= 6, "bounded facet");
                w.closeListMenu();
                b.query.text = "Fixture 013";
                b.search();
                break;
            case 14:
                check(!b.matches.empty() && b.index.at(b.matches.front()).liveId == 0x00050000FA00000DULL, "ranked result");
                if (!done) w.OnListMenuChosen(w.listMenu, 1);
                break;
            case 15:
                check(w.menuActions.size() && w.menuActions.label(0) == "Start", "live detail");
                check(w.libraryGrid->getSelectedGame() == focus && !w.launchInProgress, "grid focus");
                w.applySearch("Fixture 014");
                select(w, "Show on grid");
                check(!w.listMenu && w.libraryGrid->getSelectedGame() == 0x00050000FA00000DULL && !w.libraryGrid->isSearching(), "show outside filter");
                w.jumpToId(focus);
                b.query.text = "mairo kart";
                b.search();
                break;
            case 16:
                check(!b.matches.empty() && b.index.approximate(), "spelling");
                w.closeListMenu();
                b.query.text      = "AMKE01";
                b.query.year      = 2014;
                b.query.platform  = "Wii U";
                b.query.genre     = "racing";
                b.query.publisher = "Nintendo";
                b.query.players   = 4;
                b.search();
                break;
            case 17:
                check(b.matches.size() == 1 && b.index.at(b.matches.front()).key == "U:AMKE01", "catalog facets");
                if (!done) w.OnListMenuChosen(w.listMenu, 1);
                for (const auto &label : w.menuActions.labels()) check(label != "Start", "catalog launch");
                select(w, "Game information");
                select(w, "View cover");
                break;
            case 18: {
                if (!b.cover.empty() && ++wait < 120) {
                    --stage;
                    return;
                }
                check(b.cover.empty() && w.listMenu->hasCover(), "cover upload");
                select(w, "Back to title");
                check(w.libraryGrid->getSelectedGame() == focus && !w.launchInProgress, "catalog focus");
                const auto stats = w.frameIntervals.snapshot(), cpu = w.frameMetrics.snapshot();
                DEBUG_FUNCTION_LINE("Search frames count=%u fps_x10=%u p95_us=%u peak_us=%u cpu_p95_us=%u", stats.count, stats.fpsTenths(), stats.p95Us, stats.peakUs, cpu.p95Us);
                if (!done) {
                    w.closeListMenu();
                    b.open({});
                    w.OnListMenuCancelled(w.listMenu);
                }
                break;
            }
            case 20:
                check(w.emulators && w.emulators->loaded && w.emulators->systems.size() == 3, "emulator inventory");
                check(w.emulators->scan == EmulatorLibrary::Scan::Ready, "native folder scan");
                check(w.emulators->fileCount == (b.liveCount == 1000 ? 10000u : 3u), "SD backups");
                select(w, "Emulators & folders");
                select(w, "NES");
                check(w.menuActions.detail == "sd:/fceugx/roms/", "NES directory");
                select(w, "Other systems");
                w.OnListMenuCancelled(w.listMenu);
                select(w, "Platform");
                select(w, "NES");
                break;
            case 21:
                select(w, "Collection");
                select(w, "Family");
                select(w, "Browse games");
                break;
            case 22:
                check(w.emulators->hits.size() == 1, "collection");
                select(w, "Example");
                for (const auto &label : w.menuActions.labels()) check(label.find("Open ") != 0, "unknown adapter");
                select(w, "Game information");
                break;
            case 23:
                check(w.listMenu->hasCover() && w.menuActions.hint.find("File size") == 0, "platform art");
                select(w, "Back to game");
                select(w, "Controller profile");
                select(w, "Any controller");
                break;
            case 24:
                w.closeListMenu();
                check(w.gameProfiles.set("R:1234567890ABCDEF", "Fixture|A|B"), "profile write");
                if (!done) w.checkControllerProfile(
                        "R:1234567890ABCDEF", [this] { check(false, "unconfirmed pad"); }, [&w] { w.openPluginFiles(); });
                break;
            case 25:
                select(w, "Cancel");
                check(w.gameProfiles.set("R:1234567890ABCDEF", ""), "profile reset");
                select(w, "Manage in Aroma");
                break;
            case 26:
                select(w, "Aroma menu controls");
                w.closeListMenu();
                w.emulators->platform = "gba";
                w.emulators->collection.clear();
                w.emulators->search();
                break;
            case 27:
                select(w, "Missing");
                select(w, "Game information");
                break;
            case 28: {
                check(w.menuActions.hint.find("File missing") == 0, "missing file");
                w.closeListMenu();
                w.emulators->platform = "snes";
                w.emulators->search();
                break;
            }
            case 29:
                check(w.emulators->hits.size() == 1 && w.emulators->index.entries()[w.emulators->hits[0]].liveId == 0x00050000FA00000DULL, "virtual console identity");
                select(w, "Fixture 013");
                check(w.menuActions.size() == 3 && w.menuActions.label(0) == "Start installed game", "native route");
                select(w, "Controller profile");
                select(w, "Any controller");
                check(!w.launchInProgress && w.libraryGrid->getSelectedGame() == focus, "classic focus");
                if (!done) w.closeListMenu();
                break;
        }
    }
};
