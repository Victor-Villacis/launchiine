#include "MainWindow.h"
#include "SystemApps.h"
#include "game/Folders.h"
#include "game/GameDb.h"
#include "game/GridOrder.h"
#include "game/TitleId.h"
#include "gui/GamePicker.h"
#include "gui/PlazaView.h"
#include "system/StartupHealth.h"
#include <algorithm>
#include <coreinit/core.h>
#include <ctime>
#include <sysapp/switch.h>
#include <utility>

namespace {
    using World = QuickSettings::World;
    constexpr const char *sceneName(World world) {
        switch (world) {
            case World::Courtyard:
                return "Classic courtyard";
            case World::Market:
                return "Market Day";
            case World::Sky:
                return "Sky Islands";
            case World::Night:
                return "Lantern Lane";
            default:
                return "From pack";
        }
    }

    std::string versionLabel(const Updates::Entry &entry) {
        auto from = entry.installed ? "v" + std::to_string(entry.installed) : "No patch seen";
        return from + "  to  v" + std::to_string(entry.latest);
    }

    std::string statusLabel(const Updates::Snapshot &updates) {
        std::string label;
        switch (updates.status) {
            case Updates::Status::Idle:
                return "Waiting for the version list";
            case Updates::Status::Checking:
                return "Checking for updates";
            case Updates::Status::Cached:
                label = "Cached list";
                break;
            case Updates::Status::Online:
                label = "Online list";
                break;
            case Updates::Status::OfflineCached:
                label = "Check failed · cached list";
                break;
            case Updates::Status::Failed:
                return "Check failed · no version list";
        }
        auto now = (int64_t) time(nullptr);
        if (updates.checkedAt > 0 && now >= updates.checkedAt) {
            auto minutes = (now - updates.checkedAt) / 60;
            label += " · " + (minutes < 60 ? std::to_string(minutes) + " min ago" : std::to_string(minutes / 60) + " h ago");
        }
        return label;
    }
} // namespace

std::string MainWindow::gridLabel(uint64_t id) {
    if (Folders::isFolder(id)) return Folders::folderName(id);
    const auto *game = gameList.getGameInfo(id);
    if (game && !game->name.empty()) return game->name;
    return titleIdText(id);
}

void MainWindow::openPlazaScene(MenuActions::Action back) {
    if (StartupHealth::session().recovering()) return showNotice("Views are off in recovery");
    MenuActions menu;
    const auto saved   = QuickSettings::get().world;
    const auto view    = views.current(QuickSettings::get().plaza, QuickSettings::personal());
    const bool visible = Plaza::companion(view);
    menu.back          = [this, back] { openPlazaSetup(back, true); };
    menu.detail        = visible ? "From pack uses the courtyard by default" : "Choose a scene, then a second-screen plaza";
    menu.hint          = "Grid animation off keeps the plaza still";
    int focus          = 0;
    for (auto world : {World::Automatic, World::Courtyard, World::Market, World::Sky, World::Night}) {
        if (world == saved) focus = menu.size();
        menu.add(std::string(world == saved ? "Saved   ·   " : "") + sceneName(world), [this, world, visible, back] {
            if (!QuickSettings::setWorld(world)) return showNotice("Could not save scene");
            if (!visible && back) back();
        });
    }
    openListMenu("Plaza scene", std::move(menu), focus);
}

void MainWindow::openPlazaSetup(MenuActions::Action back, bool focusScene) {
    if (StartupHealth::session().recovering()) return showNotice("Views are off in recovery");
    using Kind = Plaza::Residents;
    MenuActions menu;
    const auto saved   = QuickSettings::get().residents;
    const auto view    = views.current(QuickSettings::get().plaza, QuickSettings::personal());
    const bool visible = Plaza::background(view) || Plaza::companion(view);
    menu.back          = back;
    menu.detail        = visible ? "Choose who walks around the plaza" : "Choose a cast, then a plaza view";
    menu.hint          = "Custom art in wiiu/launchiine/residents.lpr";
    if (plaza && plaza->residentsUnavailable(saved)) {
        menu.detail = "Using visitors instead";
        menu.hint   = saved == Kind::Custom ? "Check residents.lpr and restart the menu" : "Restart the menu to retry";
    }
    int focus = 0;
    for (auto kind : {Kind::Visitors, Kind::Heroes, Kind::Mixed, Kind::Custom}) {
        if (kind == saved) focus = menu.size();
        menu.add(std::string(kind == saved ? "Saved   ·   " : "") + Plaza::castName(kind), [this, kind, visible, back] {
            if (kind != QuickSettings::get().residents && !QuickSettings::setResidents(kind))
                return showNotice("Could not save residents");
            if (!visible && back) back();
        });
    }
    if (focusScene) focus = menu.size();
    menu.add(std::string("Scene   ·   ") + sceneName(QuickSettings::get().world), [this, back] { openPlazaScene(back); });
    openListMenu("Plaza setup", std::move(menu), focus);
}

void MainWindow::openViewSwitcher(MenuActions::Action back) {
    if (StartupHealth::session().recovering()) return showNotice("Views are off in recovery");
    using Mode = Plaza::Mode;
    MenuActions menu;
    menu.back          = back;
    const auto saved   = QuickSettings::get().plaza;
    const auto current = views.current(saved, QuickSettings::personal());
    menu.detail        = "Right stick left or right to preview views";
    menu.hint          = QuickSettings::get().motion ? "Choose a view to remember it" : "Grid animation is off · Still scenes";
    int focus          = 0;
    auto add           = [&](Mode mode, const char *name) {
        if (current == mode) focus = menu.size();
        menu.add(std::string(mode == saved ? "Saved   ·   " : "") + name, [this, mode] {
            if (QuickSettings::get().plaza != mode && !QuickSettings::setPlaza(mode)) return showNotice("Could not save view");
            views.clear();
                  });
    };
    add(Mode::Off, "Game details");
    add(Mode::Companion, "Living plaza on second screen");
    add(Mode::Gallery, "Cover gallery on second screen");
    add(Mode::Background, "Plaza behind grid + details");
    add(Mode::Both, "Plaza on both screens");
    menu.add(std::string("Plaza setup   ·   ") + Plaza::castName(QuickSettings::get().residents), [this, back] {
        openPlazaSetup([this, back] { openViewSwitcher(back); });
    });
    openListMenu("Change view", std::move(menu), focus);
}

void MainWindow::openLibraryTools() {
    MenuActions menu;
    menu.back         = [this] { openSettings(); };
    auto *grid        = activeGrid();
    const auto folder = grid->getCurrentFolder();
    menu.detail       = gameList.usbStatus().summary();
    menu.hint         = grid->isSearching() ? "Close search to arrange icons" : (folder ? Folders::folderName(folder) : "Main grid");
    menu.add("Dashboard and profiles", [this] { openDashboardSettings(); });
    menu.add("Change view", [this] { openViewSwitcher([this] { openLibraryTools(); }); });
    menu.add("Emulator library", [this] { openEmulators(false); });
    menu.add("Browse by platform", [this] { openPlatforms([this] { openLibraryTools(); }); });
    const bool rows = !folder && QuickSettings::get().layout == QuickSettings::Layout::Rows;
    if (rows && !grid->isSearching()) menu.hint = "Arrange icons in Classic or Covers";
    if (!grid->isSearching() && !rows) {
        menu.add("Arrange icons", [this] { openArrange(); });
        if (folder) {
            menu.add("Folder settings", [this, folder] { OnFolderMenuRequested(activeGrid(), folder); });
        }
    }
    menu.add("USB status", [this] { openUsbStatus([this] { openLibraryTools(); }); });
    std::string db = GameDb::busy() ? "Checking GameTDB" : "Refresh GameTDB";
    db += "  (" + std::to_string(catalog.matched()) + "/" + std::to_string(catalog.size()) + ")";
    menu.add(db, [this] { requestCatalogRefresh(); });
    menu.add("Game updates", [this] { openUpdates(); });
    menu.add("Diagnostics", [this] { openDiagnostics(); });
    openListMenu("Library and layout", std::move(menu));
}

void MainWindow::openArrange() {
    auto *grid = activeGrid();
    if (grid->isSearching()) return;
    const auto folder = grid->getCurrentFolder();
    const auto id     = grid->getSelectedGame();
    auto order        = std::make_shared<const std::vector<uint64_t>>(grid->getDisplayOrder());
    MenuActions menu;
    menu.back   = [this] { openLibraryTools(); };
    menu.detail = id ? gridLabel(id) : "Select an icon to move it";
    menu.hint   = "USB and console groups keep manual moves";
    if (order->size() > 1 && std::find(order->begin(), order->end(), id) != order->end()) {
        menu.add("Move selected icon", [this, folder, id, order] { chooseGridPage(folder, id, order); });
    }
    if (GridOrder::hasCustom(folder)) {
        menu.add("Reset order here", [this, folder, id] {
            MenuActions confirm;
            confirm.back   = [this] { openArrange(); };
            confirm.detail = folder ? Folders::folderName(folder) : "Main grid";
            confirm.hint   = "Folder membership stays the same";
            confirm.add("Reset order", [this, folder, id] {
                if (GridOrder::reset(folder)) refreshFolderViews({id}, "Default order restored");
                else
                    showNotice("Could not save the order to SD");
            });
            confirm.add("Cancel", confirm.back);
            openListMenu("Remove custom order?", std::move(confirm), 1);
        });
    }
    const bool group = !GridOrder::automatic();
    menu.add(group ? "Group games by storage" : "Turn off storage groups", [this, id, group] {
        if (!GridOrder::setAutomatic(group)) {
            showNotice("Could not save storage groups to SD");
            return;
        }
        refreshFolderViews({id, Folders::folderOf(id)}, group ? "Storage groups enabled" : "Storage groups off");
    });
    openListMenu("Arrange icons", std::move(menu));
}

void MainWindow::chooseGridPage(uint64_t folder, uint64_t id, GridSnapshot order, int32_t selected) {
    if (order->size() <= GamePicker::PER_PAGE) {
        chooseGridSlot(folder, id, order, 0);
        return;
    }
    MenuActions pages;
    pages.back   = [this] { openArrange(); };
    pages.detail = gridLabel(id);
    for (size_t i = 0; i < order->size(); i += GamePicker::PER_PAGE) {
        const auto end  = std::min(order->size(), i + GamePicker::PER_PAGE);
        const auto page = i / GamePicker::PER_PAGE;
        if (selected < 0 && std::find(order->begin() + i, order->begin() + end, id) != order->begin() + end) selected = page;
        auto label = "Page " + std::to_string(page + 1) + "    " + std::to_string(i + 1) + " - " + std::to_string(end);
        pages.add(label, [this, folder, id, order, i] { chooseGridSlot(folder, id, order, i); });
    }
    openListMenu("Choose a destination page", std::move(pages), selected);
}

void MainWindow::chooseGridSlot(uint64_t folder, uint64_t id, GridSnapshot order, size_t first) {
    MenuActions slots;
    slots.back = [this, folder, id, order, first] {
        if (order->size() <= GamePicker::PER_PAGE) openArrange();
        else
            chooseGridPage(folder, id, order, first / GamePicker::PER_PAGE);
    };
    int32_t selected = 0;
    slots.detail     = gridLabel(id);
    slots.hint       = "Other icons shift to make room";
    for (size_t i = first; i < std::min(order->size(), first + GamePicker::PER_PAGE); ++i) {
        const auto occupant = (*order)[i];
        if (occupant == id) selected = i - first;
        slots.add(std::to_string(i + 1) + "   " + (occupant == id ? "Current position" : gridLabel(occupant)), [this, folder, id, order, i] {
            auto *grid = activeGrid();
            if (grid->isSearching() || grid->getCurrentFolder() != folder || *order != grid->getDisplayOrder()) {
                showNotice("Library changed. Choose a position again.");
                return;
            }
            if ((*order)[i] == id) return;
            if (!GridOrder::move(folder, *order, id, i)) {
                showNotice("Could not save the order to SD");
                return;
            }
            refreshFolderViews({id}, "Moved to position " + std::to_string(i + 1));
        });
    }
    openListMenu("Choose a position", std::move(slots), selected);
}

void MainWindow::openUsbStatus(MenuActions::Action back) {
    const auto status = gameList.usbStatus();
    MenuActions menu;
    menu.back   = back;
    menu.detail = std::string(status.volumeLabel()) + " · " + std::to_string(status.successfulScans) + "/" + std::to_string(status.scans) + " scans OK";
    menu.hint   = status.scans ? status.scanDetails() : "Searching for up to three minutes";
    menu.detail += status.finished ? " · done" : " · scanning";
    menu.add("Show latest scan", [this, back] { openUsbStatus(back); });
    menu.add("Missing games?", [this, back] {
        MenuActions help;
        help.back   = [this, back] { openUsbStatus(back); };
        help.detail = "Check the drive in the original menu.";
        help.hint   = "Power off before checking cables.";
        help.add("Original Wii U Menu", [this] { openOriginalMenu(); });
        openListMenu("Missing USB games", std::move(help));
    });
    openListMenu(status.summary(), std::move(menu));
}

void MainWindow::openDiagnostics() {
    const auto frames = frameMetrics.snapshot();
    auto ms           = [](uint32_t us) {
        const auto tenths = (static_cast<uint64_t>(us) + 50) / 100;
        return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " ms";
    };
    MenuActions menu;
    menu.back   = [this] { openLibraryTools(); };
    menu.detail = "Mean " + ms(frames.meanUs) + " · peak " + ms(frames.peakUs);
    menu.hint   = std::to_string(frames.slow) + " of " + std::to_string(frames.count) + " above 20 ms · before VSync";
    menu.add("Refresh snapshot", [this] { openDiagnostics(); });
    menu.add("Frame timing and CPU", [this, frames, ms] {
        MenuActions detail;
        detail.back   = [this] { openDiagnostics(); };
        detail.detail = "P95 " + ms(frames.p95Us) + " · P99 " + ms(frames.p99Us);
        detail.hint   = std::to_string(frames.overBudget) + "/" + std::to_string(frames.count) + " above 16.67 ms · before VSync";
        detail.add("Back to diagnostics", detail.back);
        openListMenu(std::to_string(OSGetCoreCount()) + " CPU cores · rendering on core " + std::to_string(OSGetCoreId()), std::move(detail));
    });
    menu.add("Frame pacing and icons", [this, ms] {
        const auto gaps = frameIntervals.snapshot();
        MenuActions detail;
        detail.back   = [this] { openDiagnostics(); };
        detail.detail = "Mean " + ms(gaps.meanUs) + " · P95 " + ms(gaps.p95Us) + " · peak " + ms(gaps.peakUs);
        detail.hint   = std::to_string(uploadedIcons()) + " icons uploaded · " + std::to_string(deferredIcons()) + " waiting for view";
        detail.add("Back to diagnostics", detail.back);
        const auto rate    = gaps.fpsTenths();
        const auto heading = gaps.elapsedUs ? std::to_string(rate / 10) + "." + std::to_string(rate % 10) + " FPS · " + std::to_string(gaps.count) + " intervals"
                                            : "Frame rate pending";
        openListMenu(heading, std::move(detail));
    });
    menu.add("Cover activity", [this] { openCoverActivity(); });
    menu.add("USB status", [this] { openUsbStatus([this] { openDiagnostics(); }); });
    openListMenu("Diagnostics · recent frames", std::move(menu));
}

void MainWindow::openCoverActivity() {
    const auto stats = GameDb::metrics();
    MenuActions menu;
    menu.back   = [this] { openDiagnostics(); };
    menu.detail = std::to_string(stats.memoryHits) + " RAM hits · " + std::to_string(stats.diskHits) + " from SD · " + std::to_string(stats.downloads) + " downloaded";
    menu.hint   = "GameTDB · " + std::to_string(stats.requests) + " requests · " + std::to_string(stats.failures) + " errors";
    menu.add("Refresh snapshot", [this] { openCoverActivity(); });
    openListMenu("Cover activity · this session", std::move(menu));
}

void MainWindow::openApplets() {
    const auto launch = [this](uint64_t id) { OnGameLaunchSplashScreen(nullptr, id); };
    auto menu         = SystemApps::build(
                    gameList.snapshot(), launch,
                    [this, launch](SystemApps::Guide guide) {
                auto confirmation = SystemApps::confirm(
                                guide, launch, [this] { openOriginalMenu(); }, [this] { openApplets(); });
                openListMenu(guide.label, std::move(confirmation), guide.initialRow());
                    },
                    [this] { openControllerCenter([this] { openApplets(); }); });
    menu.back = [this] { openSettings(); };
    menu.add("Users", [this] { openUsers(); });
    menu.add("Game updates", [this] { openUpdates(); });
    openListMenu("System apps", std::move(menu));
}

void MainWindow::addDownloads(MenuActions &menu) {
    for (auto *game : gameList.snapshot()) {
        if (TitleLauncher::appletFor(game->titleId) == TitleLauncher::Applet::Downloads) {
            menu.add("Download Management", [this, id = game->titleId] { OnGameLaunchSplashScreen(nullptr, id); });
            break;
        }
    }
}

void MainWindow::openUpdates() {
    auto snapshot   = Updates::snapshot();
    const auto scan = gameList.usbStatus();
    MenuActions menu;
    menu.back   = [this] { openLibraryTools(); };
    menu.detail = statusLabel(snapshot);
    if (scan.mediaError) menu.hint = scan.summary();
    else if (scan.scanFailed() || scan.latestGames < scan.seenGames)
        menu.hint = "Library scan may be incomplete";
    else if (!scan.finished)
        menu.hint = "Still scanning installed titles";
    else if (snapshot.status == Updates::Status::Checking)
        menu.hint = "Choose Show results to refresh this view";
    else if (snapshot.status != Updates::Status::Failed)
        menu.hint = "Only games in the version list are checked";
    if (snapshot.status == Updates::Status::Checking) {
        menu.add("Show results", [this] { openUpdates(); });
    } else {
        menu.add("Check now", [this] {
            Updates::refresh();
            openUpdates();
        });
    }
    if (!snapshot.available.empty()) {
        menu.add("Review games  (" + std::to_string(snapshot.available.size()) + ")", [this] { reviewUpdates(); });
    } else if (snapshot.status == Updates::Status::Cached || snapshot.status == Updates::Status::Online) {
        menu.detail += " · none found";
    }
    addDownloads(menu);
    menu.add("Original Wii U Menu", [this] { openOriginalMenu(); });
    openListMenu("Game updates", std::move(menu));
}

void MainWindow::reviewUpdates(uint64_t selected) {
    auto list = Updates::snapshot();
    if (list.available.empty()) {
        openUpdates();
        return;
    }
    MenuActions games;
    games.back   = [this] { openUpdates(); };
    games.detail = statusLabel(list);
    games.hint   = "Choose a game to compare patch versions";
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (auto entry : list.available) rows.emplace_back(gridLabel(entry.titleId), entry.titleId);
    std::sort(rows.begin(), rows.end());
    int32_t focus = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto id = rows[i].second;
        if (id == selected) focus = i;
        games.add(rows[i].first, [this, id] { openUpdateDetail(id); });
    }
    openListMenu("Possible game updates", std::move(games), focus);
}

void MainWindow::openUpdateDetail(uint64_t id) {
    // A late USB scan can discover the patch while this list is open.
    const auto list  = Updates::snapshot();
    const auto found = std::find_if(list.available.begin(), list.available.end(), [id](const auto &row) { return row.titleId == id; });
    MenuActions menu;
    menu.back = [this, id] { reviewUpdates(id); };
    if (found == list.available.end()) {
        menu.detail = "No longer on the update list";
        menu.add("Review games", menu.back);
        openListMenu(gridLabel(id), std::move(menu));
        return;
    }
    const auto entry = *found;
    menu.detail      = versionLabel(entry) + "    " + titleIdText(entry.titleId);
    menu.hint        = "Start this game in the original menu online";
    menu.add("Original Wii U Menu", [this] { openOriginalMenu(); });
    addDownloads(menu);
    openListMenu(gridLabel(entry.titleId), std::move(menu));
}

void MainWindow::openUsers() {
    MenuActions menu;
    menu.back           = [this] { openSettings(); };
    const auto current  = Accounts::currentSlot();
    const auto primary  = Accounts::defaultSlot();
    const auto accounts = Accounts::list(Accounts::Images::None);
    auto name           = [&](uint8_t slot) {
        for (const auto &user : accounts) {
            if (user.slot == slot && !user.name.empty()) return user.name;
        }
        return slot ? "User " + std::to_string(slot) : std::string("Unknown");
    };
    menu.detail = "Playing as " + name(current);
    menu.hint   = primary ? "Default user · " + name(primary) : "No default · choose at startup";
    if (!accounts.empty()) menu.add("Switch user", [this] { openAccountSelect(true); });
    menu.add("Add a user", [this] { openUserGuide(true); });
    menu.add("Change default user", [this] { openUserGuide(false); });
    openListMenu("Users", std::move(menu));
}

void MainWindow::openUserGuide(bool add) {
    MenuActions menu;
    menu.back   = [this] { openUsers(); };
    menu.detail = add ? "Select your Mii, then Switch User." : "Switch to the user you want first.";
    menu.hint   = add ? "Choose Add New User." : "Select the Mii and change the default.";
    menu.add("Original Wii U Menu", [this] { openOriginalMenu(); });
    openListMenu(add ? "Add a user" : "Change default user", std::move(menu));
}
