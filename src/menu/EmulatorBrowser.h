#pragma once
#include "game/EmulatorLibrary.h"
#include <functional>
#include <string>
#include <vector>

class MainWindow;
class EmulatorBrowser {
public:
    explicit EmulatorBrowser(MainWindow &parent) : window(parent) {}
    void open(bool fromSearch, std::function<void()> parent = {});

private:
#ifdef LAUNCHIINE_CEMU_LIBRARY
    friend class CemuStress;
#endif
    using Action = std::function<void()>;
    using App    = EmulatorLibrary::App;
    MainWindow &window;
    EmulatorLibrary::Index index;
    std::vector<size_t> hits;
    std::vector<std::string> systems, collections, fileSystems;
    std::string platform, collection, query;
    Action back;
    bool loaded = false, indexed = false;
    std::vector<EmulatorLibrary::Entry> installedGames() const;

    size_t fileCount           = 0;
    EmulatorLibrary::Scan scan = EmulatorLibrary::Scan::Ready;
    struct SystemRange {
        std::string system;
        size_t first = 0, count = 0;
    };
    std::vector<SystemRange> shelves;
    size_t selectedSystem = 0;
    void buildShelves();
    void platformShelf(size_t focus);
    void gameShelf(size_t slot, size_t focus);
    void home();
    void folders();
    void folder(const std::string &system);
    void startApp(const App &app, const std::string &system, Action retry);
    void confirmApp(const App &app, Action cancel, Action proceed, const std::string &detail);
    void filter(bool bySystem, size_t first = 0, size_t end = 0);
    void search(bool filesOnly = false);
    void page(size_t position);
    void jump(size_t begin, size_t end, size_t position);
    void details(size_t position);
    void preferences(const std::string &key, const std::string &system, Action done);
    void preview(size_t position);
    void confirm(size_t position, const App &app);
    void launch(size_t position, const App &app);
    std::vector<App> apps(const std::string &system) const;
};
