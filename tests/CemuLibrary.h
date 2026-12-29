#pragma once
#include "menu/EmulatorBrowser.h"
#include "menu/LibraryBrowser.h"
#include <cstdio>

// Test-only, deliberately limited to a disposable Cemu profile. Use dialog
// commands instead of an emulated keyboard or a game launch request.
class CemuStress {
    unsigned stage = 0, frame = 0, wait = 0;
    bool done       = false;
    uint64_t focus  = 0;
    OSTime previous = 0;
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
                if (!done) DEBUG_FUNCTION_LINE("Universal test PASS pages=2 detail=1 wishlist=2 query=3 package=1 poster=1 cancel=1 emulators=2 vc=1 profiles=1 plugins=1");
                done = true;
                break;
        }
    }
};
