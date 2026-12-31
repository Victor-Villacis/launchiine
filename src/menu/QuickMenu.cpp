#include "GameSuggestions.h"
#include "MainWindow.h"
#include "game/Folders.h"
#include "game/Sounds.h"
#include "gui/PageDots.h"
#include "system/StartupHealth.h"
#include <gui/GuiController.h>

namespace {
    const char *favoriteLabel(uint64_t id) {
        return QuickMenu::favorite(QuickSettings::get(), id) ? "Remove from favorites" : "Add to favorites";
    }
    std::string toggle(const char *name, bool enabled) {
        return std::string(name) + (enabled ? "   ·   On" : "   ·   Off");
    }
    constexpr const char *SAVE_ERROR = "Could not save Quick menu settings";
} // namespace

void MainWindow::drawHints(CVideo *video) {
    auto *grid   = activeGrid();
    visibleHints = {};
    if (dialogActive()) return;
    // Dot interaction is independent of the hint preference. Record which
    // layout was actually presented before the next USB scan can change it.
    visibleHints.tv             = gridOnTv;
    visibleHints.displayVersion = grid->getDisplayOrderVersion();
    if (grid->isSearching()) return drawSearchBar(video);
    const auto &prefs = QuickSettings::get();
    // Long notices use the full width of this same footer.
    if (grid->searchNotice().empty() && QuickMenu::libraryVisible(prefs.layout, grid->getCurrentFolder(), StartupHealth::session().recovering())) {
        visibleHints.library = hints.drawLibrary(video);
    }
    if (!grid->canShowHints() || !hints.available()) return;
    const int alpha = hintTimer.alpha(prefs.hints, prefs.motion);
    if (!alpha) return;
    const auto id = grid->getSelectedGame();
    hints.draw(video, badgeWiiRemote, Folders::isFolder(id), alpha, lastWpadChannel);
    if (alpha >= 96) {
        visibleHints.id     = id;
        visibleHints.remote = badgeWiiRemote;
    }
}

bool MainWindow::handleGridTap(const GuiController &controller) {
    const bool pad = controller.chan & GuiTrigger::CHANNEL_1;
    if (pad == gridOnTv) return false;
    if (pad ? !QuickMenu::newTouch(controller.data.touched, controller.data.validPointer, controller.lastData.touched)
            : (!controller.data.validPointer || controller.data.buttons_d != GuiTrigger::BUTTON_A)) return false;
    auto *grid   = activeGrid();
    const auto x = controller.data.x, y = controller.data.y;
    if (visibleHints.library && HintTargets::libraryHit(x, y)) {
        if (!visibleHints.currentGrid(gridOnTv, grid->getDisplayOrderVersion()) || grid->isSearching() || !grid->searchNotice().empty() ||
            !QuickMenu::libraryVisible(QuickSettings::get().layout, grid->getCurrentFolder(), StartupHealth::session().recovering())) return false;
        openGameFolders();
        return true;
    }
    if (PageDots::inBand(y)) {
        if (!visibleHints.currentGrid(gridOnTv, grid->getDisplayOrderVersion())) return false;
        const auto page = PageDots(grid->pageCount(), width).hit(x, y);
        if (page < 0) return false;
        const auto order = grid->getDisplayOrder();
        const auto index = size_t(page) * GamePicker::PER_PAGE;
        if (index < order.size()) jumpToId(order[index]);
        return true;
    }
    if (grid->isSearching() && visibleHints.currentGrid(gridOnTv, grid->getDisplayOrderVersion()) && handleSearchTap(x, y)) return true;
    if (!grid->canShowHints()) return false;
    const auto id = grid->getSelectedGame();
    using HintTargets::Action;
    switch (visibleHints.hit(x, y, id, gridOnTv)) {
        case Action::Start:
            grid->activateSelection();
            break;
        case Action::Organize:
            OnFolderMenuRequested(grid, id);
            break;
        case Action::Menu:
            openSettings();
            break;
        case Action::Quick:
            openQuickMenu(false);
            break;
        case Action::Search:
            search();
            break;
        case Action::Swap:
            setGridOnTv(!gridOnTv);
            break;
        case Action::Pages:
            quickFromSettings = false;
            choosePage(std::make_shared<const std::vector<uint64_t>>(grid->getDisplayOrder()));
            break;
        default:
            return false;
    }
    return true;
}

void MainWindow::openQuickMenu(bool fromSettings) {
    quickFromSettings = fromSettings;
    const auto &prefs = QuickSettings::get();
    const auto id     = activeGrid()->getSelectedGame();
    MenuActions menu;
    if (fromSettings) menu.back = [this] { openSettings(); };
    menu.detail = id ? gridLabel(id) : "Choose a game to add a favorite";
    menu.add("Console library", [this] { openUniversal(); });
    // Bind a small snapshot to the displayed labels. A late USB title
    // must never replace the game under a button in an open dialog.
    auto games = GameSuggestions::recentGames(prefs, [this](uint64_t game) { return gameList.getGameInfo(game) != nullptr; });
    if (!games.empty()) {
        auto titles = std::make_shared<const std::vector<uint64_t>>(std::move(games));
        menu.add("Continue Playing   ·   " + gridLabel(titles->front()), [this, titles] { openContinuePlaying(titles); });
        for (auto previous : *titles) {
            if (previous == id) continue;
            menu.add("Previous game   ·   " + gridLabel(previous), [this, previous] { openSavedTitle(true, previous); });
            break;
        }
    } else if (prefs.history) {
        menu.add("Recent launches   (" + std::to_string(prefs.recent.size()) + ")", [this] { openSavedTitles(true); });
    }
    menu.add("Favorites   (" + std::to_string(prefs.favorites.size()) + ")", [this] { openSavedTitles(false); });
    if (QuickMenu::eligible(id)) {
        menu.add(favoriteLabel(id), [this, id] { changeFavorite(id, [this] { openQuickMenu(quickFromSettings); }); });
    }
    // The full order only belongs to the actual page chooser. Opening
    // the Quick menu needs just two scalar values, even at 1,000 tiles.
    const auto count = activeGrid()->pageCount();
    if (count > 1) {
        const auto page = std::max(0, activeGrid()->resultPosition()) / GamePicker::PER_PAGE;
        menu.add("Jump to page   ·   " + std::to_string(page + 1) + " / " + std::to_string(count), [this] {
            auto order = std::make_shared<const std::vector<uint64_t>>(activeGrid()->getDisplayOrder());
            if (order->empty()) return showNotice("Library changed. Choose a page again.");
            choosePage(order);
        });
    }
    if (activeGrid()->isSearching()) menu.add("Refine results", [this] { openSearchTools(); });
    else if (!prefs.pinnedSearch.empty())
        menu.add("Pinned search   ·   " + prefs.pinnedSearch, [this] { applySearch(QuickSettings::get().pinnedSearch); });
    menu.add("Discover games", [this] { openSuggestions(false); });
    menu.add("Menu preferences", [this] { openPreferences(); });
    openListMenu("Quick menu", std::move(menu));
}

void MainWindow::choosePage(GridSnapshot order, int32_t group) {
    const auto count    = QuickMenu::pages(order->size());
    const auto current  = QuickMenu::current(*order, activeGrid()->getSelectedGame());
    constexpr auto step = QuickMenu::GROUP_SIZE;
    MenuActions menu;
    menu.back   = [this] { openQuickMenu(quickFromSettings); };
    menu.detail = "Page " + std::to_string(current + 1) + " of " + std::to_string(count);
    if (group < 0 && count > step) {
        for (size_t i = 0; i < count; i += step) {
            const auto range = std::to_string(i + 1) + " - " + std::to_string(std::min(count, i + step));
            menu.add(range + "   ·   " + gridLabel((*order)[i * GamePicker::PER_PAGE]), [this, order, i] { choosePage(order, i / step); });
        }
        openListMenu("Choose a page range", std::move(menu), current / step);
        return;
    }
    if (group >= 0) menu.back = [this, order] { choosePage(order); };
    size_t first = group < 0 ? 0 : size_t(group) * step;
    for (size_t i = first; i < std::min(count, first + step); ++i) {
        menu.add(std::to_string(i + 1) + "   ·   " + gridLabel((*order)[i * GamePicker::PER_PAGE]), [this, order, i] { jumpToPage(*order, i); });
    }
    openListMenu("Jump to page", std::move(menu), current >= first && current < first + step ? current - first : 0);
}

void MainWindow::jumpToPage(const std::vector<uint64_t> &order, size_t page) {
    auto *grid    = activeGrid();
    const auto id = QuickMenu::target(order, grid->getDisplayOrder(), page);
    if (!id) {
        showNotice("Library changed. Choose a page again.");
        return;
    }
    jumpToId(id);
}

void MainWindow::jumpToId(uint64_t id) {
    activeGrid()->jumpTo(id);
    gameList.setFocusTitle(id);
    Sounds::play(Sounds::Id::Page);
}

void MainWindow::openContinuePlaying(GridSnapshot titles, size_t slot) {
    const auto &prefs = QuickSettings::get();
    if (!prefs.history || !titles || slot >= titles->size()) return openQuickMenu(quickFromSettings);
    const auto id = titles->at(slot);
    if (!GameSuggestions::contains(prefs.recent, id) || !isCatalogTitleId(id)) return openQuickMenu(quickFromSettings);

    MenuActions menu;
    menu.back                = [this] { openQuickMenu(quickFromSettings); };
    auto *info               = gameList.getGameInfo(id);
    const auto count         = titles->size();
    const std::string device = info ? storageLabel(*info) : "Missing";
    menu.detail              = std::to_string(slot + 1) + " / " + std::to_string(count) + "   ·   " + device + "   ·   " + titleIdText(id);
    menu.hint                = count > 1 ? "Left / Right to browse · Starts normally" : "Opens the game from its normal start screen";
    if (info) {
        menu.add("Start", [this, id] { OnGameLaunchSplashScreen(nullptr, id); });
    } else {
        menu.add("Check again", [this, titles, slot] { openContinuePlaying(titles, slot); });
    }
    if (count > 1) {
        const auto next = (slot + 1) % count;
        menu.rightRow   = menu.size();
        menu.add("Next   ·   " + gridLabel(titles->at(next)), [this, titles, next] { openContinuePlaying(titles, next); });
        if (count == 2) {
            menu.leftRow = menu.rightRow;
        } else {
            const auto previous = slot ? slot - 1 : count - 1;
            menu.leftRow        = menu.size();
            menu.add("Previous   ·   " + gridLabel(titles->at(previous)), [this, titles, previous] { openContinuePlaying(titles, previous); });
        }
    }
    menu.add("All recent launches", [this, id] { openSavedTitles(true, id); });
    menu.add(favoriteLabel(id), [this, titles, slot, id] {
        changeFavorite(id, [this, titles, slot] { openContinuePlaying(titles, slot); });
    });
    openListMenu(gridLabel(id), std::move(menu));
}

void MainWindow::openSuggestions(bool arrivals, uint64_t focus) {
    MenuActions menu;
    menu.back     = [this] { openQuickMenu(quickFromSettings); };
    int32_t index = 0;
    auto add      = [&](uint64_t id, const std::string &reason) {
        if (id == focus) index = menu.size();
        menu.add(reason + "   ·   " + gridLabel(id), [this, arrivals, id] { openSavedEntry(id, [this, arrivals, id] { openSuggestions(arrivals, id); }); });
    };
    if (arrivals) {
        // Only the loader's live snapshots can supply this shelf. These
        // are late detections, never inferred dates of installation.
        const auto titles = gameList.snapshot();
        for (auto it = titles.rbegin(); it != titles.rend() && menu.size() < QuickSettings::MAX_RECENT; ++it) {
            const auto *game = *it;
            if (game->discoveredLate && isCatalogTitleId(game->titleId)) add(game->titleId, storageLabel(*game));
        }
        menu.detail = menu.size() ? "Up to 12 found after the first scan" : "No later arrivals yet";
        menu.hint   = "Discovery order can differ from install date";
        menu.add("Refresh", [this] { openSuggestions(true); });
        menu.add("For you", [this] { openSuggestions(false); });
    } else {
        const auto &prefs = QuickSettings::get();
        const auto picks  = GameSuggestions::suggest(
                 prefs, QuickSettings::personal(),
                 [this](uint64_t id) { return gameList.getGameInfo(id) != nullptr; }, PlayStats::mostPlayed);
        for (auto id : picks) add(id, QuickMenu::favorite(prefs, id) ? "Favorite" : "Most played");
        menu.detail = picks.empty() ? "No other games to suggest yet" : prefs.history ? "Games outside your recent list"
                                                                                      : "From your favorites";
        menu.hint   = prefs.history && QuickSettings::personal() ? "Favorites and available local play records" : "Add favorites from the Quick menu";
        menu.add("Later arrivals", [this] { openSuggestions(true); });
    }
    openListMenu(arrivals ? "Later arrivals" : "For you", std::move(menu), index);
}

void MainWindow::openSavedTitles(bool recent, uint64_t focus) {
    const auto &prefs = QuickSettings::get();
    const auto &ids   = recent ? prefs.recent : prefs.favorites;
    MenuActions menu;
    menu.back     = [this] { openQuickMenu(quickFromSettings); };
    int32_t index = 0;
    for (auto id : ids) {
        if (id == focus) index = menu.size();
        auto *info          = gameList.getGameInfo(id);
        std::string storage = info ? storageLabel(*info) : "Missing";
        menu.add((storage.empty() ? "" : storage + "   ·   ") + gridLabel(id), [this, recent, id] { openSavedTitle(recent, id); });
    }
    if (ids.empty()) {
        menu.detail = recent ? "Games and apps you start appear here" : "Select a game and open Quick menu";
        menu.add("Return to Quick menu", menu.back);
    }
    openListMenu(recent ? "Recent launches" : "Favorites", std::move(menu), index);
}

void MainWindow::openSavedTitle(bool recent, uint64_t id) {
    openSavedEntry(id, [this, recent, id] { openSavedTitles(recent, id); });
}

void MainWindow::openSavedEntry(uint64_t id, MenuActions::Action back) {
    if (!QuickMenu::eligible(id)) return back();
    MenuActions menu;
    menu.back   = std::move(back);
    auto *info  = gameList.getGameInfo(id);
    menu.detail = titleIdText(id);
    if (info) {
        menu.hint = storageLabel(*info);
        menu.add("Start", [this, id] { OnGameLaunchSplashScreen(nullptr, id); });
    } else {
        menu.hint = "Missing from the current scan";
        menu.add("Check again", [this, id, back = menu.back] { openSavedEntry(id, back); });
    }
    if (info || QuickMenu::favorite(QuickSettings::get(), id)) {
        menu.add(favoriteLabel(id), [this, id, back = menu.back] { changeFavorite(id, back); });
    }
    openListMenu(gridLabel(id), std::move(menu));
}

void MainWindow::changeFavorite(uint64_t id, MenuActions::Action done) {
    const auto &prefs = QuickSettings::get();
    if (!QuickMenu::favorite(prefs, id) && prefs.favorites.size() >= QuickSettings::MAX_FAVORITES) {
        showNotice("Favorites full. Remove one first.");
    } else if (QuickSettings::toggleFavorite(id))
        done();
    else
        showNotice(SAVE_ERROR);
}

void MainWindow::openPreferences(int32_t focus) {
    const auto &prefs = QuickSettings::get();
    using QuickSettings::Hints;
    MenuActions menu;
    menu.back   = [this] { openQuickMenu(quickFromSettings); };
    menu.detail = QuickSettings::personal() ? "My library · personal settings" : "Shared settings · all users";
    auto option = [&](std::string label, auto change) {
        menu.add(label, [this, index = menu.size(), change] {
            if (change()) openPreferences(index);
            else
                showNotice(SAVE_ERROR);
        });
    };
    auto mode = prefs.hints == Hints::Auto ? "Auto" : prefs.hints == Hints::Always ? "Always"
                                                                                   : "Off";
    option(std::string("Button hints   ·   ") + mode, [next = QuickMenu::next(prefs.hints)] { return QuickSettings::setHints(next); });
    option(toggle("Menu music", prefs.music), [this, enabled = !prefs.music] {
        if (!QuickSettings::setMusic(enabled)) return false;
        setMusicEnabled(enabled);
        return true;
    });
    option(toggle("Sound effects", prefs.effects), [enabled = !prefs.effects] { return QuickSettings::setEffects(enabled); });
    option(toggle("Grid animation", prefs.motion), [enabled = !prefs.motion] { return QuickSettings::setMotion(enabled); });
    if (prefs.history) {
        menu.add(toggle("Recent launches", true), [this] { confirmHistoryChange(true); });
        if (!prefs.recent.empty()) menu.add("Clear recent launches", [this] { confirmHistoryChange(false); });
    } else {
        option(toggle("Recent launches", false), [] { return QuickSettings::setHistory(true); });
    }
    if (QuickSettings::usingPrevious()) menu.detail = "Previous settings · read only";
    menu.hint = "Skip fade · audio starts after the grid";
    option(toggle("Fast startup (next boot)", prefs.ultraFast), [enabled = !prefs.ultraFast] { return QuickSettings::setUltraFast(enabled); });
    openListMenu("Menu preferences", std::move(menu), focus);
}

void MainWindow::confirmHistoryChange(bool disable) {
    MenuActions menu;
    menu.detail = QuickSettings::personal() ? "Clears your personal list" : "Clears the shared list for all users";
    menu.hint   = "Favorites and game saves stay in place";
    menu.back   = [this, disable] { openPreferences(disable ? 4 : 5); };
    menu.add(disable ? "Clear and turn off" : "Clear list", [this, disable] {
        if (disable ? QuickSettings::setHistory(false) : QuickSettings::clearRecent()) openPreferences(4);
        else
            showNotice(SAVE_ERROR);
    });
    menu.add("Cancel", menu.back);
    openListMenu("Clear recent launches?", std::move(menu), 1);
}
