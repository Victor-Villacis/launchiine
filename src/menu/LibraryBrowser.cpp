#include "LibraryBrowser.h"
#include "EmulatorBrowser.h"
#include "MainWindow.h"
#include "PathLines.h"
#include "fs/FSUtils.h"
#include "game/Folders.h"
#include "game/GameDb.h"
#include "game/GameDbMatch.h"
#include "game/PackageCheck.h"
#include "game/SearchTags.h"
#include "utils/logger.h"
#include <algorithm>
#include <coreinit/time.h>
#include <cstdlib>
#include <utility>

namespace {
    using namespace OfflineLibrary;
    constexpr size_t PAGE      = 3;
    constexpr const char *PATH = "fs:/vol/external01/wiiu/launchiine/library-v1.tsv";

    std::string platform(const gameInfo &info) {
        const auto tag = SearchTags::platform(info.titleId, info.appType, info.productCode);
        if (isHomebrewTitle(info.titleId)) return "Homebrew";
        if (tag == "wii vwii") return "Wii";
        if (tag.find("snes") != tag.npos) return "Super NES";
        if (tag.find("nes") != tag.npos) return "NES";
        if (tag.find("n64") != tag.npos) return "Nintendo 64";
        if (tag.find("nds") != tag.npos) return "Nintendo DS";
        if (tag.find("gba") != tag.npos) return "Game Boy Advance";
        if (tag.find("tg16") != tag.npos) return "TurboGrafx-16";
        return tag.find("vc ") == 0 ? "Virtual Console" : "Wii U";
    }

    std::string scopeName(const Query &q) {
        if (q.wishlistOnly) return "Wishlist";
        if (q.scope == Scope::Mine) return "Installed games & apps";
        return q.scope == Scope::Installers ? "SD installers" : "All Games";
    }

    std::string status(const Entry &item) {
        if (item.liveId) return item.storage.empty() ? "Installed" : std::string(item.storage);
        if (item.kind == "Update") return "Update";
        return item.folder.empty() ? "Catalog" : "SD list";
    }

    std::string summary(const Query &q) {
        std::string label = q.text;
        auto add          = [&](const std::string &part) {
            if (!part.empty()) label += (label.empty() ? "" : " · ") + part;
        };
        add(q.platform);
        add(q.genre);
        if (q.players) add(std::to_string(q.players) + "+ players");
        if (q.year) add(std::to_string(q.year));
        add(q.publisher);
        return label.empty() ? "All titles" : label;
    }

    std::string subtitle(const Entry &item) {
        std::string label(item.platform);
        for (auto part : {item.region, item.kind}) {
            if (!part.empty() && part != item.platform && part != "WiiU" && part != "Game") label += " · " + std::string(part);
        }
        if (item.year) label += " · " + std::to_string(item.year);
        if (item.players) label += " · " + std::to_string(item.players) + "P";
        return label;
    }

    bool loadIndex(Index &index) {
        uint8_t *raw   = nullptr;
        uint32_t bytes = 0;
        if (FSUtils::LoadFileToMem(PATH, &raw, &bytes, Index::MAX_BYTES) <= 0 || !raw) return false;
        std::unique_ptr<uint8_t, decltype(&free)> buffer(raw, free);
        std::string data(reinterpret_cast<const char *>(buffer.get()), bytes);
        buffer.reset();
        return index.parse(std::move(data));
    }
} // namespace

void LibraryBrowser::run(const std::string &label, Action job, Action done, bool saving) {
    // Cancel long directory scans cooperatively. Writes still finish and
    // the slot stays occupied until poll() has consumed the job.
    cancelScan.store(false, std::memory_order_relaxed);
    finished = std::move(done);
    MenuActions menu;
    menu.back   = [this] { cancelScan.store(true, std::memory_order_relaxed); finished = {}; };
    menu.detail = saving ? "Saving continues if you go back" : "Press Back to cancel";
    menu.silent = true;
    menu.add(saving ? "Return to grid" : "Cancel", menu.back);
#ifdef LAUNCHIINE_CEMU_LIBRARY
    const auto before = OSGetTime();
#endif
    window.openListMenu(label, std::move(menu));
#ifdef LAUNCHIINE_CEMU_LIBRARY
    const auto panel = OSGetTime();
#endif
    const bool queued = worker.submit(std::move(job));
#ifdef LAUNCHIINE_CEMU_LIBRARY
    DEBUG_FUNCTION_LINE("Search dispatch panel_us=%lld submit_us=%lld", OSTicksToMicroseconds(panel - before), OSTicksToMicroseconds(OSGetTime() - panel));
#endif
    if (!queued) {
        finished = {};
        window.closeListMenu();
        window.showNotice("Search worker unavailable. Try again.");
    }
}

void LibraryBrowser::stop() {
    cancelScan.store(true, std::memory_order_relaxed);
    finished = {};
    worker.stop();
}

void LibraryBrowser::poll() {
    bool success;
    if (worker.consume(success)) {
        failed    = !success;
        auto done = std::exchange(finished, {});
        if (failed && done) {
            window.closeListMenu();
            window.showNotice("Search interrupted. Reopen to retry.");
        } else if (done)
            done();
    }
    if (cover.empty()) return;
    if (!window.listMenu || !window.menuActions.coverPreview) {
        cover.clear();
        return;
    }
    if (coverGeneration == GameDb::generation()) return;
    coverGeneration = GameDb::generation();
    std::shared_ptr<const GameDb::Cover> art;
    auto state = GameDb::getCover(cover, art);
    if (state == GameDb::CoverState::Pending) return;
    bool shown = art && window.listMenu->setCover(art->width, art->height, art->pixels.data());
    window.listMenu->setDetail(shown ? "Cover from GameTDB" : "Cover unavailable");
    cover.clear();
}

void LibraryBrowser::open(std::string text, bool browse, size_t focus) {
    if (worker.busy()) return window.showNotice("Search is finishing. Try again.");
    query      = {};
    query.text = std::move(text);
    matches.clear();
    writable          = !browse && wishlist.load(Wishlist::profilePath());
    const auto &prefs = QuickSettings::get();
    std::vector<OfflineLibrary::Live> titles;
    auto snapshot      = window.gameList.snapshot();
    const size_t ready = std::min(snapshot.size(), window.gameList.readyTitleCount());
    scanning           = ready < snapshot.size();
    titles.reserve(ready);
    for (size_t i = 0; i < ready; ++i) {
        auto &t = *snapshot[i];
        if (!QuickMenu::eligible(t.titleId)) continue;
        titles.push_back({t.titleId, t.longName.empty() ? t.name : t.longName, t.productCode, platform(t),
                          storageLabel(t), QuickMenu::favorite(prefs, t.titleId), t.name});
    }
    liveCount    = titles.size();
    auto prepare = [this, browse, titles = std::move(titles)]() mutable {
        const auto start = OSGetTime();
        if (!loaded) loaded = loadIndex(index);
        index.bind(std::move(titles));
        if (browse) groups.rebuild(index, index.boundTitles());
        DEBUG_FUNCTION_LINE("Offline index ready=%u records=%u live=%u ms=%lld", unsigned(loaded), unsigned(index.size()), unsigned(liveCount), OSTicksToMilliseconds(OSGetTime() - start));
    };
    run(loaded ? "Checking your library" : "Opening offline library", std::move(prepare), [this, browse, focus] { if(browse) folders(focus); else scopes(); });
}

namespace {
    using Group = GameSources::Group;
    struct Source {
        Group group;
        const char *name;
        const char *mark;
        const char *description;
        uint32_t color;
    };
    constexpr Source sources[] = {
            {Group::Native, "Wii U", "U", "Wii U releases", 0x08759a},
            {Group::Digital, "eShop", "e", "Digital releases", 0xab4a14},
            {Group::VC, "Virtual Console", "VC", "Installed classics", 0x6645af},
            {Group::Count, "SD emulators", "SD", "Browse by system", 0x08755e},
            {Group::Wii, "Wii", "Wii", "Wii mode", 0x4460a0},
            {Group::Apps, "Apps", "APP", "Channels and apps", 0x9a3467},
            {Group::Other, "Other", "?", "Unclassified titles", 0x486579},
            {Group::Count, "Refresh", "+", "Recheck library", 0x475365},
    };
    constexpr size_t sdSlot = 3;
    static_assert(sources[sdSlot].group == Group::Count);
} // namespace

void LibraryBrowser::folders(size_t focus) {
    MenuActions menu;
    menu.detail = scanning ? "Still reading games. Choose Refresh when ready." : !loaded ? "Offline index missing. Unclassified games appear in Other."
                                                                                         : "Installed games by category and separate SD emulator files";
    menu.shelf  = std::make_shared<Shelf::Page>(std::size(sources), focus, [this](size_t next) { folders(next); });
    for (size_t slot = menu.shelf->first(); slot < menu.shelf->end(); ++slot) {
        const auto &source = sources[slot];
        std::string note   = source.description;
        if (source.group != Group::Count) note = std::to_string(groups.titles(source.group).size()) + "  ·  " + note;
        menu.shelf->add(Shelf::Kind::Folder, source.name, std::move(note), source.mark, source.color);
        menu.add(source.name, [this, slot] {
            if (slot == sdSlot) {
                if (!window.emulators) window.emulators = std::make_unique<EmulatorBrowser>(window);
                return window.emulators->open(false, [this, slot] { folders(slot); });
            }
            if (sources[slot].group == Group::Count) return open({}, true, slot);
            installed(slot);
        });
    }
    window.openListMenu("Library", std::move(menu));
}

void LibraryBrowser::installed(size_t slot, size_t focus) {
    const auto &source = sources[slot];
    const auto &titles = groups.titles(source.group);
    MenuActions menu;
    menu.back        = [this, slot] { folders(slot); };
    const auto title = std::string("Library   /   ") + source.name;
    if (titles.empty()) {
        menu.detail = scanning ? "Still scanning for games" : "No titles in this folder";
        menu.hint   = !loaded ? "Check the offline index or try Other" : "Refresh to check for new titles";
        menu.add("Refresh library", [this, slot] { open({}, true, slot); });
        menu.add("Back", menu.back);
        return window.openListMenu(title, std::move(menu), 1);
    }

    menu.detail = std::to_string(titles.size()) + (titles.size() == 1 ? " installed title" : " installed titles");
    menu.shelf  = std::make_shared<Shelf::Page>(titles.size(), focus, [this, slot](size_t next) { installed(slot, next); });
    for (size_t i = menu.shelf->first(); i < menu.shelf->end(); ++i) {
        auto id           = titles[i];
        auto *info        = window.gameList.getGameInfo(id);
        std::string label = info ? (info->longName.empty() ? info->name : info->longName) : "";
        if (label.empty()) label = titleIdText(id);
        std::replace(label.begin(), label.end(), '\n', ' ');
        std::replace(label.begin(), label.end(), '\r', ' ');
        std::string location = info ? storageLabel(*info) : "Unavailable";
        if (location.empty()) location = "Installed";
        if (info && source.group == Group::VC) {
            const auto system = platform(*info);
            if (system != "Wii U") location = system + "  ·  " + location;
        }
        menu.shelf->add(Shelf::Kind::Installed, label, location, source.mark, source.color, id);
        // Same live preflight, profile and Wii display path as a Classic tile.
        menu.add(label, [this, id] { window.OnGameLaunchSplashScreen(nullptr, id); });
    }
    window.openListMenu(title, std::move(menu));
}

void LibraryBrowser::scopes() {
    MenuActions menu;
    menu.back   = [this] { window.openQuickMenu(window.quickFromSettings); };
    menu.detail = loaded ? "Choose where to search" : "Offline index missing or damaged";
    menu.hint   = loaded ? "SD installers are an inventory only" : "Installed titles still work without an index";
    if (scanning) menu.hint = "Still scanning · Refresh installed titles";
    auto add = [&](Scope scope, size_t count) {
        OfflineLibrary::Query q;
        q.scope = scope;
        menu.add(scopeName(q) + "   ·   " + std::to_string(count), [this, scope] { select(scope); });
    };
    add(Scope::Mine, liveCount);
    if (loaded) {
        add(Scope::Installers, index.installers());
        add(Scope::All, index.size());
    } else {
        menu.add("Where to put the index", [this] { message("sd:/wiiu/launchiine/library-v1.tsv", [this] { scopes(); }); });
    }
    if (loaded && writable) menu.add("Wishlist   ·   " + std::to_string(wishlist.keys().size()), [this] { select(Scope::All, true); });
    else if (loaded)
        menu.add("Wishlist unavailable", [this] { message("Check your profile and wishlist.txt", [this] { scopes(); }); });
    menu.add("Emulator library", [this] { window.openEmulators(true); });
    menu.add("Refresh installed titles", [this] { open(query.text); });
    window.openListMenu("Console library", std::move(menu));
}

void LibraryBrowser::select(Scope scope, bool wishlistOnly) {
    auto text          = std::move(query.text);
    query              = {};
    query.scope        = scope;
    query.wishlistOnly = wishlistOnly;
    if (!wishlistOnly) query.text = std::move(text);
    search();
}

void LibraryBrowser::search() {
    auto find = [this] {
        const auto start = OSGetTime();
        matches          = index.search(query, wishlist.keys());
        DEBUG_FUNCTION_LINE("Universal results scope=%u hits=%u us=%lld", unsigned(query.scope), unsigned(matches.size()), OSTicksToMicroseconds(OSGetTime() - start));
    };
    run("Searching offline", std::move(find), [this] { page(); });
}

void LibraryBrowser::page(size_t position) {
    MenuActions menu;
    menu.back = [this] { scopes(); };
    if (position >= matches.size()) position = 0;
    const size_t begin = position / PAGE * PAGE;
    const size_t end   = std::min(begin + PAGE, matches.size());
    menu.detail        = summary(query);
    menu.hint          = matches.empty() ? "No results · Try fewer filters" : (index.approximate() ? "Similar spelling · " : "") + std::to_string(begin + 1) + "–" + std::to_string(end) + " of " + std::to_string(matches.size());
    menu.add("Search and filters", [this, position] { refine(position); });
    for (size_t i = begin; i < end; ++i) {
        const auto &item  = index.at(matches[i]);
        std::string badge = status(item);
        if (item.liveId && QuickMenu::favorite(QuickSettings::get(), item.liveId)) badge += " · Fav";
        if (loaded && wishlist.keys().count(std::string(item.key))) badge += " · Wish";
        menu.add(badge + "   " + std::string(item.title), [this, i] { details(i); });
    }
    if (begin) {
        menu.leftRow = menu.size();
        menu.add("Previous", [this, begin] { page(begin - PAGE); });
    }
    if (end < matches.size()) {
        menu.rightRow = menu.size();
        menu.add("Next", [this, end] { page(end); });
    }
    window.openListMenu(scopeName(query), std::move(menu), matches.empty() ? 0 : static_cast<int>(position - begin + 1));
}

void LibraryBrowser::edit(size_t position) {
    window.onFolderName    = {};
    window.libraryPrefill  = query.text;
    window.libraryKeyboard = [this, position](bool confirmed, const std::string &text) {
        if (!confirmed) return refine(position);
        query.text = text;
        search();
    };
    window.pendingKeyboardFrames = 10;
}

void LibraryBrowser::refine(size_t position) {
    MenuActions menu;
    menu.back   = [this, position] { page(position); };
    menu.detail = summary(query);
    menu.hint   = "Try a name, initials, product code or title ID";
    menu.add(query.text.empty() ? "Enter search" : "Edit search", [this, position] { edit(position); });
    menu.add("Filter results", [this, position] { facets(position); });
    if (matches.size() > PAGE) menu.add("Jump to results", [this, position] { jump(position, 0, (matches.size() + PAGE - 1) / PAGE); });
    menu.add("Clear search and filters", [this] { query.text.clear(); select(query.scope, query.wishlistOnly); });
    menu.add("Switch collection", [this] { scopes(); });
    window.openListMenu(scopeName(query), std::move(menu));
}

void LibraryBrowser::location(const std::string &path, Action back, size_t first) {
    const auto lines = PathLines::split(path);
    if (first >= lines.size()) return message("Location unavailable", std::move(back));
    MenuActions menu;
    menu.detail = lines[first];
    if (first + 1 < lines.size()) menu.hint = lines[first + 1];
    menu.back = back;
    if (first + 2 < lines.size()) {
        menu.rightRow = menu.size();
        menu.add("Next", [this, path, back, first] { location(path, back, first + 2); });
    }
    if (first) {
        menu.leftRow = menu.size();
        menu.add("Previous", [this, path, back, first] { location(path, back, first - 2); });
    }
    menu.add("Return", std::move(back));
    window.openListMenu("Location   ·   " + std::to_string(first / 2 + 1) + " / " + std::to_string((lines.size() + 1) / 2), std::move(menu));
}

void LibraryBrowser::message(const std::string &text, Action back) {
    MenuActions menu;
    menu.detail = text;
    menu.back   = back;
    menu.add("Return", std::move(back));
    window.openListMenu("Offline library", std::move(menu));
}

void LibraryBrowser::facets(size_t position) {
    MenuActions menu;
    menu.back   = [this, position] { refine(position); };
    menu.detail = summary(query);
    auto add    = [&](Facet field, const std::string &label, const std::string &value) {
        menu.add(label + "   ·   " + (value.empty() ? "Any" : value), [this, position, field] { choose(field, position); });
    };
    add(Facet::Platform, "Platform", query.platform);
    add(Facet::Genre, "Genre", query.genre);
    menu.add("Local players   ·   " + (query.players ? std::to_string(query.players) + "+" : std::string("Any")), [this, position] { players(position); });
    add(Facet::Year, "Release year", query.year ? std::to_string(query.year) : "");
    add(Facet::Publisher, "Publisher", query.publisher);
    menu.add("Show results", [this, position] { page(position); });
    window.openListMenu("Filter results", std::move(menu));
}

// Bound each dialog to six controls even when the publisher list or a
// broad search spans thousands of rows. Split into progressively smaller ranges.
void LibraryBrowser::choose(Facet field, size_t position, size_t begin, size_t end) {
    const auto &values = index.facets(field);
    if (!end) end = values.size();
    MenuActions menu;
    menu.back   = [this, position] { facets(position); };
    menu.detail = values.empty() ? "No catalog data for this filter" : "Choose a value or clear this filter";
    auto apply  = [this, field](const std::string &value) {
        switch (field) {
            case Facet::Platform:
                query.platform = value;
                break;
            case Facet::Genre:
                query.genre = value;
                break;
            case Facet::Publisher:
                query.publisher = value;
                break;
            case Facet::Year:
                query.year = std::strtoul(value.c_str(), nullptr, 10);
                break;
        }
        search();
    };
    menu.add("Any", [apply] { apply(""); });
    const size_t step = (end - begin + 4) / 5;
    for (size_t first = begin; first < end; first += step) {
        const auto next = std::min(end, first + step);
        if (first + 1 == next) menu.add(values[first], [apply, value = values[first]] { apply(value); });
        else
            menu.add(values[first] + "  –  " + values[next - 1], [this, field, position, first, next] { choose(field, position, first, next); });
    }
    const char *label = field == Facet::Platform ? "Platform" : field == Facet::Publisher ? "Publisher"
                                                        : field == Facet::Genre           ? "Genre"
                                                                                          : "Release year";
    window.openListMenu(label, std::move(menu));
}

void LibraryBrowser::players(size_t position) {
    MenuActions menu;
    menu.back   = [this, position] { facets(position); };
    menu.detail = "Minimum supported local players";
    for (unsigned n : {0u, 2u, 3u, 4u, 5u, 8u}) {
        menu.add(n ? std::to_string(n) + " or more" : "Any", [this, n] { query.players=n; search(); });
    }
    window.openListMenu("Multiplayer", std::move(menu));
}

void LibraryBrowser::jump(size_t position, size_t begin, size_t end) {
    MenuActions menu;
    menu.back         = [this, position] { page(position); };
    menu.detail       = "Jump by result number";
    const size_t step = (end - begin + 5) / 6;
    for (size_t first = begin; first < end; first += step) {
        const size_t next       = std::min(first + step, end);
        const std::string range = std::to_string(first * PAGE + 1) + "–" + std::to_string(std::min(next * PAGE, matches.size()));
        const auto &item        = index.at(matches[first * PAGE]);
        menu.add(range + "   ·   " + std::string(item.title), [this, position, first, next] {
            if (first + 1 == next) page(first * PAGE);
            else
                jump(position, first, next);
        });
    }
    window.openListMenu("Jump to results", std::move(menu));
}

void LibraryBrowser::details(size_t position) {
    const auto &item = index.at(matches[position]);
    const auto live  = item.liveId;
    MenuActions menu;
    menu.back   = [this, position] { page(position); };
    menu.detail = subtitle(item);
    menu.hint   = live ? "Installed · " + status(item) : item.folder.empty() ? "Catalog only · No live match"
                                                                             : "SD inventory · Check only, no install";
    if (live && window.gameList.getGameInfo(live)) {
        // Neither a catalog ID nor a package ever enters the launch path.
        menu.add("Start", [this, live] { window.OnGameLaunchSplashScreen(nullptr, live); });
        menu.add("Show on grid", [this, live] {
            auto *grid = window.activeGrid();
            grid->jumpTo(live);
            if (grid->getSelectedGame() != live) {
                if (grid->isSearching()) grid->setFilter("");
                grid->openFolder(Folders::folderOf(live));
                grid->jumpTo(live);
            }
            if (grid->getSelectedGame() != live) return window.showNotice("Library changed. Refresh installed titles.");
            window.gameList.setFocusTitle(live);
            window.resetStartupFocus();
        });
        if (isCatalogTitleId(live)) menu.add("Controller profile", [this, live, position] {
            window.chooseControllerProfile("T:" + titleIdText(live), window.gridLabel(live), [this, position] { details(position); });
        });
        std::string label = QuickMenu::favorite(QuickSettings::get(), live) ? "Remove from favorites" : "Add to favorites";
        menu.add(label, [this, live, position] {
            window.changeFavorite(live, [this, position] { details(position); });
        });
    }
    if (!item.folder.empty()) menu.add(item.kind == "Update" ? "Check update package" : "Check SD package", [this, position] { package(position); });
    if (loaded && writable) {
        const std::string key(item.key);
        menu.add(wishlist.keys().count(key) ? "Remove from wishlist" : "Add to wishlist", [this, key, position] {
            saveWish(position, key);
        });
    }
    menu.add("Game information", [this, position] {
        const auto &entry = index.at(matches[position]);
        MenuActions info;
        info.back            = [this, position] { details(position); };
        info.detail          = entry.publisher.empty() ? "Publisher unknown" : std::string(entry.publisher);
        info.hint            = entry.genre.empty() ? "Genre unknown" : std::string(entry.genre);
        const auto id        = entry.liveId ? entry.liveId : entry.titleId;
        std::string identity = id ? titleIdText(id) : "";
        if (!entry.product.empty()) identity += (identity.empty() ? "" : " · ") + std::string(entry.product);
        const bool fromCatalog = entry.key.substr(0, 2) == "U:" || entry.key.substr(0, 2) == "W:";
        if (fromCatalog && GameDbMatch::validId(std::string(entry.product))) {
            auto key = (entry.key[0] == 'W' ? "wii/" : "wiiu/") + std::string(entry.product);
            info.add("View cover", [this, position, key] { poster(position, key); });
        }
        if (!entry.aliases.empty()) {
            info.add("Other names", [this, position] {
                auto names = index.at(matches[position]).aliases;
                MenuActions aliases;
                aliases.back   = [this, position] { details(position); };
                aliases.detail = "Select a name to return";
                while (!names.empty()) {
                    auto at = names.find('|');
                    if (at) aliases.add(std::string(names.substr(0, at)), aliases.back);
                    if (at == names.npos) break;
                    names.remove_prefix(at + 1);
                }
                window.openListMenu("Other names", std::move(aliases));
            });
        }
        info.add("Back to title", info.back);
        window.openListMenu(identity.empty() ? "Game information" : identity, std::move(info));
    });
    window.openListMenu(std::string(item.title), std::move(menu), live ? 1 : 0);
}

void LibraryBrowser::saveWish(size_t position, const std::string &key) {
    auto saved = std::make_shared<bool>(false);
    auto save  = [this, saved, key, profile = Wishlist::profilePath()] {
        *saved = wishlist.toggle(key, profile);
    };
    auto result = [this, saved, position] {
        if (!*saved) return message("Could not save wishlist", [this, position] { details(position); });
        if (query.wishlistOnly) search();
        else
            details(position);
    };
    run("Saving wishlist", std::move(save), std::move(result), true);
}

void LibraryBrowser::package(size_t position) {
    const auto &item = index.at(matches[position]);
    auto result      = std::make_shared<PackageCheck::State>(PackageCheck::State::Unreadable);
    auto read        = [item, result] { *result = PackageCheck::check(std::string(item.folder), item.titleId); };
    auto show        = [this, result, position, item] {
        const auto state = *result;
        MenuActions menu;
        menu.back         = [this, position] { details(position); };
        menu.detail       = std::string(item.kind) + " · " + titleIdText(item.titleId);
        menu.hint         = state == PackageCheck::State::Present ? "ID matches · Other files unchecked" : "Refresh the inventory if packages moved";
        const char *title = "Cannot read metadata";
        if (state == PackageCheck::State::Present) title = "Found on SD";
        if (state == PackageCheck::State::Different) title = "Different package ID";
        if (state == PackageCheck::State::Missing) title = "Package not found";
        menu.add("Back to title", menu.back);
        menu.add("Package location", [this, position] {
            location("sd:/install/" + std::string(index.at(matches[position]).folder), [this, position] { details(position); });
               });
        window.openListMenu(title, std::move(menu));
    };
    run("Checking package", std::move(read), std::move(show));
}

void LibraryBrowser::poster(size_t position, std::string key) {
    MenuActions menu;
    menu.back         = [this, position] { cover.clear(); details(position); };
    menu.detail       = "Looking for cover";
    menu.hint         = "Local cache first · GameTDB when online";
    menu.coverPreview = true;
    menu.add("Back to title", menu.back);
    window.openListMenu(std::string(index.at(matches[position]).title), std::move(menu));
    cover           = std::move(key);
    coverGeneration = GameDb::generation() - 1;
    GameDb::startCoverWorker();
    poll();
}
