#include "EmulatorBrowser.h"
#include "LibraryBrowser.h"
#include "MainWindow.h"
#include "ShelfPage.h"
#include "fs/FSUtils.h"
#include "game/GameDb.h"
#include "system/StartupHealth.h"
#include "utils/logger.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <set>

namespace {
    constexpr size_t PAGE       = 3;
    constexpr const char *INDEX = "fs:/vol/external01/wiiu/launchiine/emulator-v1.tsv";

    struct SystemStyle {
        const char *id, *mark;
        uint32_t color;
        const char *app = nullptr;
    };
    // Systems with a native app stay visible even before the first file is added.
    constexpr SystemStyle styles[] = {
            {"nes", "NES", 0xBE393F, "FCE Ultra GX"},
            {"snes", "SNES", 0x6851AF, "Snes9x GX"},
            {"gb", "GB", 0x527539, "VBA GX"},
            {"gbc", "GBC", 0x087F82, "VBA GX"},
            {"gba", "GBA", 0x4359BB, "VBA GX"},
            {"genesis", "MD", 0x2769A2, "GenPlusGX"},
            {"n64", "N64", 0x237948},
            {"nds", "DS", 0x407489},
            {"pce", "PCE", 0xB05521},
            {"psx", "PS", 0x596783},
            {"arcade", "ARC", 0xA43C86},
    };

    SystemStyle styleFor(const std::string &system) {
        for (const auto &style : styles)
            if (style.id == system) return style;
        return {"", "SD", 0x356E82};
    }

    // Homebrew Loader can show filenames even when Homebrew on Menu
    // hides every app. This is a hint, never an executable or launch path.
    std::string overlayHint(const std::string &system) {
        const char *app = styleFor(system).app;
        return app ? std::string("L + R + Down   ·   ") + app : "Homebrew Loader   ·   L + R + Down";
    }

    std::string join(const std::initializer_list<std::string> &parts) {
        std::string result;
        for (auto &value : parts)
            if (!value.empty()) result += (result.empty() ? "" : " · ") + value;
        return result;
    }
} // namespace

void MainWindow::openEmulators(bool fromSearch) {
    if (StartupHealth::session().recovering()) return showNotice("Emulator library off in recovery");
    if (!browser || browser->needsReset()) {
        emulators.reset();
        browser    = std::make_unique<LibraryBrowser>(*this);
        fromSearch = false;
    }
    if (browser->worker.busy()) return showNotice("Finishing search. Try again.");
    if (!emulators) emulators = std::make_unique<EmulatorBrowser>(*this);
    emulators->open(fromSearch);
}

// Copy only published titles on the menu thread. A file row can never
// supply a title ID or turn into an installed game by matching a title.
std::vector<EmulatorLibrary::Entry> EmulatorBrowser::installedGames() const {
    std::vector<EmulatorLibrary::Entry> titles;
    auto snapshot = window.gameList.snapshot();
    auto ready    = std::min(snapshot.size(), window.gameList.readyTitleCount());
    for (size_t i = 0; i < ready; ++i) {
        const auto &t = *snapshot[i];
        if (!isCatalogTitleId(t.titleId) || t.appType == 0x8000002e) continue;
        auto system = EmulatorLibrary::virtualPlatform(t.productCode);
        if (system.empty()) continue;
        EmulatorLibrary::Entry e;
        e.platform   = std::move(system);
        e.title      = t.longName.empty() ? t.name : t.longName;
        e.liveId     = t.titleId;
        e.collection = std::string("Installed · ") + storageLabel(t);
        auto key     = window.catalog.keyFor(t.titleId);
        GameDb::Info info;
        if (!key.empty() && GameDb::get(key, info)) {
            e.publisher = std::move(info.publisher);
            e.genre     = std::move(info.genre);
            e.year      = std::move(info.year);
            e.players   = std::move(info.players);
        }
        titles.push_back(std::move(e));
    }
    return titles;
}

void EmulatorBrowser::open(bool fromSearch, Action parent) {
    const bool visual = bool(parent);
    if (visual) back = std::move(parent);
    else
        back = [this, fromSearch] {
            if (fromSearch) window.browser->scopes();
            else
                window.openLibraryTools();
        };
    platform.clear();
    collection.clear();
    query = !visual && fromSearch ? window.browser->query.text : "";
    window.gameProfiles.select();
    hits.clear();
    shelves.clear();
    auto load = [this, visual, cancel = &window.browser->cancelScan, installed = visual ? std::vector<EmulatorLibrary::Entry>{} : installedGames()]() mutable {
        if (!indexed) {
            uint8_t *raw   = nullptr;
            uint32_t bytes = 0;
            const auto n   = FSUtils::LoadFileToMem(INDEX, &raw, &bytes, EmulatorLibrary::Index::MAX_BYTES);
            std::unique_ptr<uint8_t, decltype(&free)> buffer(raw, free);
            if (n > 0 && buffer && static_cast<uint32_t>(n) == bytes) {
                std::string text(reinterpret_cast<char *>(buffer.get()), bytes);
                buffer.reset();
                indexed = index.parse(std::move(text));
            }
        }
        // Only this explicit browser visit touches the native emulator folders.
        // No inline scans on the grid, at boot or during search.
        scan = index.scanNative(cancel);
        if (scan == EmulatorLibrary::Scan::Cancelled) return;
        if (visual) return buildShelves();
        std::sort(installed.begin(), installed.end(), [](const auto &a, const auto &b) { return a.title < b.title; });
        index.bindInstalled(std::move(installed));
        fileCount = 0;
        std::set<std::string> files;
        std::set<std::string> platforms, names;
        for (const auto &e : index.entries()) {
            platforms.insert(e.platform);
            if (!e.liveId) {
                files.insert(e.platform);
                ++fileCount;
            }
            if (!e.collection.empty()) names.insert(e.collection);
        }
        systems.assign(platforms.begin(), platforms.end());
        collections.assign(names.begin(), names.end());
        fileSystems.assign(files.begin(), files.end());
        loaded = !index.entries().empty();
        DEBUG_FUNCTION_LINE("Emulator index entries=%u systems=%u collections=%u", unsigned(index.entries().size()), unsigned(systems.size()), unsigned(collections.size()));
    };
    window.browser->run("Reading emulator library", std::move(load), [this, visual] {
        if (visual) platformShelf(0);
        else
            home();
    });
}

// On the scan worker, group only disk rows. A previous advanced search may
// have bound live Virtual Console titles to this same index.
void EmulatorBrowser::buildShelves() {
    const auto &rows = index.entries();
    hits.reserve(rows.size());
    for (size_t i = 0; i < rows.size(); ++i)
        if (!rows[i].liveId) hits.push_back(i);
    fileCount = hits.size();
    std::sort(hits.begin(), hits.end(), [&](size_t a, size_t b) {
        if (rows[a].platform != rows[b].platform) return rows[a].platform < rows[b].platform;
        if (index.sortTitle(a) != index.sortTitle(b)) return index.sortTitle(a) < index.sortTitle(b);
        if (rows[a].path != rows[b].path) return rows[a].path < rows[b].path;
        return rows[a].key < rows[b].key;
    });

    for (const auto &style : styles)
        if (style.app) shelves.push_back({style.id});
    for (size_t first = 0; first < hits.size();) {
        const auto &system = rows[hits[first]].platform;
        size_t end         = first + 1;
        while (end < hits.size() && rows[hits[end]].platform == system) ++end;
        auto slot = std::find_if(shelves.begin(), shelves.end(), [&](const auto &s) { return s.system == system; });
        if (slot == shelves.end()) shelves.push_back({system, first, end - first});
        else {
            slot->first = first;
            slot->count = end - first;
        }
        first = end;
    }
}

void EmulatorBrowser::platformShelf(size_t focus) {
    MenuActions menu;
    menu.back   = back;
    menu.detail = "Choose a system to see its games or SD folder";
    if (scan == EmulatorLibrary::Scan::Limit) menu.detail = "Scan limit · SD list may be out of date";
    if (scan == EmulatorLibrary::Scan::Error) menu.detail = "Scan failed · SD list may be out of date";
    menu.shelf = std::make_shared<Shelf::Page>(shelves.size(), focus, [this](size_t next) { platformShelf(next); });
    for (size_t i = menu.shelf->first(); i < menu.shelf->end(); ++i) {
        const auto &s             = shelves[i];
        const auto style          = styleFor(s.system);
        const auto label          = EmulatorLibrary::label(s.system);
        const auto note           = s.count ? std::to_string(s.count) + (s.count == 1 ? " file" : " files") : "Folder setup";
        const std::string purpose = style.app ? join({style.app, EmulatorLibrary::nativeFolder(s.system)}) : label;
        menu.shelf->add(Shelf::Kind::Folder, label, note, style.mark, style.color, 0, purpose);
        menu.add(label, [this, i] { gameShelf(i, 0); });
    }
    window.openListMenu("Library   /   SD emulators", std::move(menu));
}

void EmulatorBrowser::gameShelf(size_t slot, size_t focus) {
    selectedSystem = slot;
    const auto &s  = shelves[slot];
    if (!s.count) return folder(s.system);
    const auto style = styleFor(s.system);
    MenuActions menu;
    menu.back   = [this, slot] { platformShelf(slot); };
    menu.detail = "Open a game for details, then select the file in the emulator";
    menu.shelf  = std::make_shared<Shelf::Page>(s.count, focus, [this, slot](size_t next) { gameShelf(slot, next); });
    for (size_t i = menu.shelf->first(); i < menu.shelf->end(); ++i) {
        const auto position = s.first + i;
        const auto &e       = index.entries()[hits[position]];
        const auto note     = e.path.size() <= 22 ? e.path : e.native ? "Emulator folder"
                                                                      : "Indexed file";
        menu.shelf->add(Shelf::Kind::Cartridge, e.title, note, style.mark, style.color);
        menu.add(e.title, [this, position] { details(position); });
    }
    window.openListMenu("SD emulators   /   " + EmulatorLibrary::label(s.system), std::move(menu));
}

void EmulatorBrowser::home() {
    MenuActions menu;
    menu.back           = back;
    const bool filtered = !platform.empty() || !collection.empty() || !query.empty();
    menu.detail         = join({EmulatorLibrary::label(platform), collection, query});
    if (menu.detail.empty()) menu.detail = std::to_string(fileCount) + (fileCount == 1 ? " SD file · " : " SD files · ") + std::to_string(index.entries().size() - fileCount) + " Virtual Console";
    std::string app = platform.empty() ? "" : window.gameProfiles.get("P:" + platform);
    menu.hint       = fileSystems.empty() ? "Choose a system to see its SD folder" : app.empty() ? "Select the game again inside the emulator"
                                                                                                 : "Preferred · " + app;
    if (scan == EmulatorLibrary::Scan::Limit) menu.hint = "Scan limit · SD list may be out of date";
    if (scan == EmulatorLibrary::Scan::Error) menu.hint = "Scan failed · SD list may be out of date";
    if (!filtered || !loaded) menu.add("Emulators & folders", [this] { folders(); });
    if (!loaded) {
        menu.add("Back", back);
        return window.openListMenu("Emulator library", std::move(menu));
    }
    if (!filtered && fileCount) menu.add("SD backups   ·   " + std::to_string(fileCount), [this] { search(true); });
    menu.add("Browse games", [this] { search(); });
    menu.add(query.empty() ? "Search games" : "Edit search", [this] {
        window.onFolderName    = {};
        window.libraryPrefill  = query;
        window.libraryKeyboard = [this](bool confirmed, const std::string &value) {
            if (!confirmed) return home();
            query = value;
            search();
        };
        window.pendingKeyboardFrames = 10;
    });
    menu.add("Platform   ·   " + (platform.empty() ? "All" : EmulatorLibrary::label(platform)), [this] { filter(true); });
    if (!collections.empty()) menu.add("Collection   ·   " + (collection.empty() ? "All" : collection), [this] { filter(false); });
    if (std::find(fileSystems.begin(), fileSystems.end(), platform) != fileSystems.end()) menu.add("Preferred emulator", [this] { preferences("P:" + platform, platform, [this] { home(); }); });
    if (filtered) menu.add("Clear filters", [this] {
        platform.clear();
        collection.clear();
        query.clear();
        home();
    });
    window.openListMenu("Emulator library", std::move(menu));
}

void EmulatorBrowser::folders() {
    MenuActions menu;
    menu.back   = [this] { home(); };
    menu.detail = "Choose a system for its backup folder";
    menu.hint   = "Reopen Emulator library to scan again";
    for (const auto &style : styles) {
        if (style.app) menu.add(EmulatorLibrary::label(style.id), [this, system = style.id] { folder(system); });
    }
    window.openListMenu("Emulators & folders", std::move(menu));
}

void EmulatorBrowser::folder(const std::string &system) {
    MenuActions menu;
    menu.back = [this] {
        if (shelves.empty()) folders();
        else
            platformShelf(selectedSystem);
    };
    menu.detail  = EmulatorLibrary::nativeFolder(system);
    auto choices = apps(system);
    menu.hint    = choices.empty() ? overlayHint(system) : "Choose the file inside the emulator";
    auto again   = [this, system] { folder(system); };
    for (const auto &app : choices) {
        menu.add("Open " + app.name, [this, system, app, again] {
            confirmApp(
                    app, again, [this, system, app, again] { startApp(app, system, again); }, EmulatorLibrary::nativeFolder(system));
        });
    }
    if (choices.empty()) menu.add("Homebrew Loader help", [this, again] {
        MenuActions help;
        help.back   = again;
        help.detail = "On the grid, press L + R + D-pad Down";
        help.hint   = "Requires the Homebrew Loader plugin";
        help.add("Back to folder", again);
        window.openListMenu("Hidden apps", std::move(help));
    });
    menu.add("Other systems", menu.back);
    window.openListMenu(EmulatorLibrary::label(system), std::move(menu));
}

void EmulatorBrowser::filter(bool bySystem, size_t first, size_t end) {
    const auto &options = bySystem ? systems : collections;
    if (!end) end = options.size();
    MenuActions menu;
    menu.back   = [this] { home(); };
    auto choose = [this, bySystem](std::string value) {
        (bySystem ? platform : collection) = std::move(value);
        home();
    };
    menu.add("All", [choose] { choose(""); });
    auto name   = [&](size_t at) { return bySystem ? EmulatorLibrary::label(options[at]) : options[at]; };
    size_t step = (end - first + 4) / 5;
    for (size_t i = first; i < end; i += step) {
        size_t next = std::min(i + step, end);
        if (next == i + 1) menu.add(name(i), [choose, value = options[i]] { choose(value); });
        else
            menu.add(name(i) + " – " + name(next - 1), [this, bySystem, i, next] { filter(bySystem, i, next); });
    }
    window.openListMenu(bySystem ? "Platform" : "Collection", std::move(menu));
}

void EmulatorBrowser::search(bool filesOnly) {
    window.browser->run(
            "Searching games", [this, filesOnly] {
            hits = index.search(query, platform, collection);
            if (filesOnly) hits.erase(std::remove_if(hits.begin(), hits.end(), [this](size_t i) { return index.entries()[i].liveId != 0; }), hits.end()); }, [this] { page(0); });
}

void EmulatorBrowser::page(size_t position) {
    MenuActions menu;
    menu.back        = [this] { home(); };
    const auto start = position / PAGE * PAGE, end = std::min(start + PAGE, hits.size());
    menu.detail = join({EmulatorLibrary::label(platform), collection, query});
    menu.hint   = hits.empty() ? "No matches · Change filters" : std::to_string(start + 1) + "–" + std::to_string(end) + " of " + std::to_string(hits.size());
    menu.add("Search and filters", menu.back);
    for (auto i = start; i < end; ++i) {
        const auto &e = index.entries()[hits[i]];
        menu.add(e.title + (e.liveId ? "   ·   Installed · " : "   ·   ") + EmulatorLibrary::label(e.platform), [this, i] { details(i); });
    }
    if (start) {
        menu.leftRow = menu.size();
        menu.add("Previous", [this, start] { page(start - PAGE); });
    }
    if (end < hits.size()) {
        menu.rightRow = menu.size();
        menu.add("Next", [this, end] { page(end); });
    }
    if (hits.size() > PAGE && !start) menu.add("Jump to results", [this, position] { jump(0, (hits.size() + PAGE - 1) / PAGE, position); });
    window.openListMenu("Emulator games", std::move(menu), hits.empty() ? 0 : 1 + position - start);
}

void EmulatorBrowser::jump(size_t begin, size_t end, size_t position) {
    MenuActions menu;
    menu.back = [this, position] { page(position); };
    auto step = (end - begin + 5) / 6;
    for (auto first = begin; first < end; first += step) {
        const auto next = std::min(end, first + step);
        auto name       = std::to_string(first * PAGE + 1) + "–" + std::to_string(std::min(next * PAGE, hits.size()));
        menu.add(name + "   " + index.entries()[hits[first * PAGE]].title, [this, first, next, position] {
            if (first + 1 == next) page(first * PAGE);
            else
                jump(first, next, position);
        });
    }
    window.openListMenu("Jump to games", std::move(menu));
}

std::vector<EmulatorBrowser::App> EmulatorBrowser::apps(const std::string &system) const {
    std::vector<App> live;
    auto snapshot = window.gameList.snapshot();
    size_t ready  = std::min(snapshot.size(), window.gameList.readyTitleCount());
    for (size_t i = 0; i < ready; ++i) {
        auto &app = *snapshot[i];
        if (isHomebrewTitle(app.titleId)) live.push_back({app.titleId, app.name});
    }
    return EmulatorLibrary::compatible(system, live);
}

void EmulatorBrowser::preferences(const std::string &key, const std::string &system, Action done) {
    MenuActions menu;
    menu.back          = done;
    const auto saved   = window.gameProfiles.get(key);
    const auto choices = apps(system);
    menu.detail        = saved.empty() ? "Automatic" : "Current · " + saved;
    menu.hint          = choices.empty() ? "No compatible Aroma apps detected" : "Choose a detected emulator";
    auto save          = [this, key, done](const std::string &name) {
        auto ok = window.gameProfiles.set(key, name);
        done();
        if (!ok) window.showNotice("Could not save emulator preference");
    };
    menu.add("Automatic", [save] { save(""); });
    for (const auto &app : choices) menu.add(app.name, [save, app] { save(app.name); });
    window.openListMenu(EmulatorLibrary::label(system), std::move(menu));
}

void EmulatorBrowser::details(size_t position) {
    const auto &e = index.entries()[hits[position]];
    MenuActions menu;
    auto again = [this, position] { details(position); };
    menu.back  = [this, position] {
        if (shelves.empty()) page(position);
        else
            gameShelf(selectedSystem, position - shelves[selectedSystem].first);
    };
    menu.detail = join({EmulatorLibrary::label(e.platform), e.year, e.genre, e.players.empty() ? "" : e.players + "P"});
    if (e.liveId) {
        menu.hint = "Virtual Console · " + e.collection;
        menu.add("Start installed game", [this, id = e.liveId] { window.OnGameLaunchSplashScreen(nullptr, id); });
        menu.add("Game information", [this, position] { preview(position); });
        menu.add("Controller profile", [this, again, key = e.key, title = e.title] { window.chooseControllerProfile("T:" + key, title, again); });
        return window.openListMenu(e.title, std::move(menu));
    }
    auto choices = apps(e.platform);
    std::string preferred;
    for (const auto &name : {window.gameProfiles.get("A:" + e.key), window.gameProfiles.get("P:" + e.platform), e.preferred}) {
        auto match = std::find_if(choices.begin(), choices.end(), [&](const auto &app) { return app.name == name; });
        if (match == choices.end()) continue;
        preferred = name;
        std::rotate(choices.begin(), match, match + 1);
        break;
    }
    menu.hint = choices.empty() ? overlayHint(e.platform) : join({e.publisher, e.collection});
    for (const auto &app : choices) {
        menu.add("Open " + app.name + (app.name == preferred ? "   ·   Preferred" : ""), [this, app, position] { confirm(position, app); });
    }
    menu.add("Game information", [this, position] { preview(position); });
    if (!shelves.empty()) menu.add("Location", [this, again, path = EmulatorLibrary::contentPath(e)] { window.browser->location(path, again); });
    menu.add("Preferred emulator", [this, again, key = e.key, system = e.platform] { preferences("A:" + key, system, again); });
    menu.add("Controller profile", [this, again, key = e.key, title = e.title] { window.chooseControllerProfile("R:" + key, title, again); });
    window.openListMenu(e.title, std::move(menu));
}

void EmulatorBrowser::preview(size_t position) {
    const auto &e = index.entries()[hits[position]];
    struct Preview {
        bool found = false;
        std::shared_ptr<const GameDb::Cover> art;
    };
    auto data = std::make_shared<Preview>();
    if (e.liveId) data->art = GameDb::peekCover(window.catalog.keyFor(e.liveId));
    auto load = [data, &e] {
        if (!e.liveId) {
            data->found = EmulatorLibrary::available(e);
            data->art   = GameDb::localPoster(e.key);
        }
        if (!data->art) data->art = GameDb::localPoster(e.platform);
    };
    auto show = [this, position, data, &e] {
        MenuActions menu;
        menu.back         = [this, position] { details(position); };
        menu.detail       = join({e.publisher, e.collection, EmulatorLibrary::label(e.platform)});
        menu.hint         = e.liveId ? "Title ID · " + e.key : data->found ? "File size matches inventory"
                                                                           : "File missing or changed";
        menu.coverPreview = bool(data->art);
        if (!e.liveId) menu.add("Location", [this, position, &e] { window.browser->location(EmulatorLibrary::contentPath(e), [this, position] { details(position); }); });
        menu.add("Back to game", menu.back);
        window.openListMenu(e.title, std::move(menu));
        if (data->art) window.listMenu->setCover(data->art->width, data->art->height, data->art->pixels.data());
    };
    window.browser->run("Reading game information", std::move(load), std::move(show));
}

void EmulatorBrowser::confirmApp(const App &app, Action cancel, Action proceed, const std::string &detail) {
    MenuActions menu;
    menu.back   = std::move(cancel);
    menu.detail = detail;
    menu.hint   = EmulatorLibrary::isRetroArch(app) ? "Core changes may freeze the console" : "Choose the game inside the emulator";
    menu.add("Cancel", menu.back);
    menu.add("Open " + app.name, std::move(proceed));
    window.openListMenu("Open emulator", std::move(menu));
}

void EmulatorBrowser::confirm(size_t position, const App &app) {
    const auto &e = index.entries()[hits[position]];
    auto cancel   = [this, position] { details(position); };
    confirmApp(
            app, cancel, [this, position, app, key = e.key, cancel] {
                window.checkControllerProfile(
                        "R:" + key, [this, position, app] { launch(position, app); }, cancel);
            },
            e.title);
}

void EmulatorBrowser::launch(size_t position, const App &app) {
    const auto &e = index.entries()[hits[position]];
    auto retry    = [this, position] { details(position); };
    if (!EmulatorLibrary::available(e)) return window.browser->message("Check the game file and emulator", retry);
    startApp(app, e.platform, std::move(retry));
}

void EmulatorBrowser::startApp(const App &app, const std::string &system, Action retry) {
    auto fail       = [this, retry] { window.browser->message("Emulator unavailable. Check the app.", retry); };
    const auto live = apps(system);
    if (std::none_of(live.begin(), live.end(), [&](const auto &found) { return found.id == app.id && found.name == app.name; })) return fail();
    auto *target = window.gameList.getGameInfo(app.id);
    if (!target || !isHomebrewTitle(target->titleId) || target->name != app.name) return fail();
    const auto plan = TitleLauncher::inspect(app.id, target->mcpInfo);
    if (plan.route != TitleLauncher::Route::Homebrew) return fail();
    // Any retry must repeat file, app, and controller checks.
    window.dispatch(plan, {}, std::move(fail));
}
