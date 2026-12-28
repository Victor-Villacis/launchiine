#include "MainWindow.h"
#include "game/QuickSettings.h"
#include "gui/SearchUi.h"

void MainWindow::applySearch(const std::string &filter) {
    currentTvFrame->setFilter(filter);
    if (currentDrcFrame != currentTvFrame) currentDrcFrame->setFilter(filter);
    gameList.setFocusTitle(activeGrid()->getSelectedGame());
}

void MainWindow::drawSearchBar(CVideo *video) {
    auto *grid = activeGrid();
    searchBar.draw(video, grid->filterText(), grid->resultPosition(), grid->resultCount(), grid->searchNotice(), lastWpadChannel, badgeWiiRemote);
}

bool MainWindow::handleSearchTap(int x, int y) {
    using SearchUi::Action;
    switch (SearchUi::hit(x, y)) {
        case Action::Edit:
            search();
            return true;
        case Action::Refine:
            openSearchTools();
            return true;
        case Action::Clear:
            applySearch("");
            inputCooldown = 10;
            return true;
        default:
            return false;
    }
}

void MainWindow::openSearchTools(int32_t focus) {
    auto *grid = activeGrid();
    if (!grid->isSearching()) return;
    const auto &filter = grid->filterText();
    const auto &prefs  = QuickSettings::get();
    MenuActions menu;
    menu.detail = SearchUi::display(filter);
    menu.hint   = "Try a title, initials, product code or title ID";
    menu.add("Edit search", [this] {
        onFolderName          = {};
        pendingKeyboardFrames = 10;
    });
    menu.add("Filter by platform or storage", [this] { openSearchScope(); });
    menu.add(std::string("Sort   ·   ") + SearchUi::name(grid->resultOrder()), [this] { openSearchOrder(); });
    if (QuickSettings::personal() || QuickSettings::usesSharedStore()) {
        menu.add(prefs.pinnedSearch == filter ? "Unpin startup search" : "Pin search at startup", [this] { confirmPinnedSearch(); });
    }
    menu.add("Quick menu", [this] { openQuickMenu(false); });
    menu.add("Clear search", [this] { applySearch(""); });
    openListMenu("Refine results", std::move(menu), focus);
}

void MainWindow::openSearchScope() {
    const auto filter = activeGrid()->filterText();
    MenuActions menu;
    menu.back   = [this] { openSearchTools(1); };
    menu.detail = SearchUi::display(filter);
    menu.hint   = "Keep the words and change where to look";
    menu.add("All platforms and storage", [this, filter] { applySearch(SearchUi::scoped(filter, "")); });
    for (const auto &scope : SearchUi::scopes) {
        menu.add(scope.name, [this, tag = scope.tag, filter] { applySearch(SearchUi::scoped(filter, tag)); });
    }
    openListMenu("Filter results", std::move(menu));
}

void MainWindow::openSearchOrder() {
    using SearchUi::Order;
    MenuActions menu;
    menu.back     = [this] { openSearchTools(2); };
    menu.detail   = "Applies until you clear this search";
    int32_t focus = 0;
    for (auto mode : {Order::Best, Order::Alphabetical, Order::Favorites, Order::Recent}) {
        if (mode == Order::Recent && !QuickSettings::get().history) continue;
        const bool selected = activeGrid()->resultOrder() == mode;
        if (selected) focus = static_cast<int32_t>(menu.size());
        menu.add(std::string(selected ? "Current   ·   " : "") + SearchUi::name(mode), [this, mode] {
            currentDrcFrame->setResultOrder(mode);
            currentTvFrame->setResultOrder(mode);
            gameList.setFocusTitle(activeGrid()->getSelectedGame());
        });
    }
    openListMenu("Sort results", std::move(menu), focus);
}

void MainWindow::confirmPinnedSearch() {
    auto filter        = activeGrid()->filterText();
    const auto &pinned = QuickSettings::get().pinnedSearch;
    const bool remove  = pinned == filter;
    MenuActions menu;
    menu.back   = [this] { openSearchTools(3); };
    menu.detail = SearchUi::display(filter);
    menu.hint   = QuickSettings::personal() ? "Only your personal library changes" : "Applies to everyone using the shared library";
    menu.add(remove ? "Remove pin" : "Open at startup", [this, filter, remove] {
        if (!remove && filter.size() > QuickSettings::MAX_PIN_BYTES) return showNotice("Shorten the search to pin it");
        if (!QuickSettings::setPinnedSearch(remove ? "" : filter)) return showNotice("Could not save search");
        openSearchTools(3);
    });
    menu.add("Cancel", menu.back);
    openListMenu(remove ? "Remove startup search?" : pinned.empty() ? "Save this search?"
                                                                    : "Replace startup search?",
                 std::move(menu), 1);
}
