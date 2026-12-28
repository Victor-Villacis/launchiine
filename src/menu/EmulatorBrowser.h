#pragma once
#include "game/EmulatorLibrary.h"
#include <functional>
#include <string>
#include <vector>

class MainWindow;
class EmulatorBrowser {
public:
    explicit EmulatorBrowser(MainWindow &parent) : window(parent) {}
    void open(bool fromSearch);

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

    void home();
    void filter(bool bySystem, size_t first = 0, size_t end = 0);
    void search();
    void page(size_t position);
    void jump(size_t begin, size_t end, size_t position);
    void details(size_t position);
    void preferences(const std::string &key, const std::string &system, Action done);
    void preview(size_t position);
    void confirm(size_t position, const App &app);
    void launch(size_t position, const App &app);
    std::vector<App> apps(const std::string &system) const;
};
