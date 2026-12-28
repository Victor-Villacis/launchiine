#pragma once
#include "MenuActions.h"
#include "system/AromaPlugins.h"
#include <memory>

// A snapshot per visit. Page changes and Back reuse it without calling WUPS.
class PluginMenu {
public:
    using Show = std::function<void(const std::string &, MenuActions, int32_t)>;
    PluginMenu(Show show, MenuActions::Action leave, bool recovery)
        : display(std::move(show)), leave(std::move(leave)), recovery(recovery) {}

    void open() const {
        auto state = std::make_shared<const AromaPlugins::Status>(recovery ? AromaPlugins::Status{} : AromaPlugins::status());
        home(state);
    }

private:
    using Snapshot = std::shared_ptr<const AromaPlugins::Status>;
    Show display;
    MenuActions::Action leave;
    bool recovery;

    void home(const Snapshot &state) const {
        MenuActions menu;
        menu.back   = leave;
        menu.detail = recovery ? "Recovery mode · Live checks skipped" : !state->loaded ? "Live status unavailable"
                                                                                        : std::to_string(*state->loaded) + " loaded by Aroma";
        menu.hint   = state->reload ? (*state->reload ? "Plugin reload queued for next launch" : "No plugin reload queued")
                                    : "Files on SD can include inactive plugins";
        menu.add("Manage in Aroma", [self = *this, state] {
            self.guide([self, state] { self.home(state); });
        });
        if (state->loaded && *state->loaded)
            menu.add("Loaded plugins", [self = *this, state] { self.loaded(state); });
        menu.add("Files on SD", [self = *this, state] {
            self.files(state, std::make_shared<const AromaPlugins::Files>(AromaPlugins::files()));
        });
        if (!recovery) menu.add("Refresh status", [self = *this] { self.open(); });
        display("Aroma plugins", std::move(menu), 0);
    }

    void guide(MenuActions::Action back) const {
        MenuActions menu;
        menu.back   = std::move(back);
        menu.detail = "Hold L + D-pad Down + Minus";
        menu.hint   = "Wii Remote · Hold B + Down + Minus";
        menu.add("Aroma menu controls", [self = *this, back = menu.back] {
            MenuActions controls;
            controls.back   = [self, back] { self.guide(back); };
            controls.detail = "A for settings · X to manage plugins";
            controls.hint   = "Keep the Launchiine helper active";
            controls.add("Back to shortcuts", controls.back);
            self.display("Inside Aroma", std::move(controls), 0);
        });
        menu.add("Return", menu.back);
        display("Open Aroma settings", std::move(menu), 0);
    }

    void loaded(const Snapshot &state, int32_t focus = 0) const {
        MenuActions menu;
        menu.back   = [self = *this, state] { self.home(state); };
        menu.detail = std::to_string(state->entries.size()) + " of " + std::to_string(*state->loaded) + " loaded plugins";
        menu.hint   = state->entries.empty() ? "Plugin metadata unavailable" : "Select a plugin for details";
        for (const auto &item : state->entries) {
            const auto row = menu.size();
            menu.add(item.name + (item.version.empty() ? "" : "   ·   " + item.version), [self = *this, state, row] {
                const auto &selected = state->entries[row];
                MenuActions info;
                info.back   = [self, state, row] { self.loaded(state, row); };
                info.detail = selected.author.empty() ? "Author unknown" : selected.author;
                info.hint   = selected.description.empty() ? "Loaded by Aroma" : selected.description;
                info.add("Manage in Aroma", [self, back = info.back] { self.guide(back); });
                info.add("Loaded plugins", info.back);
                self.display(selected.name, std::move(info), 0);
            });
        }
        if (!menu.size()) menu.add("Aroma plugins", menu.back);
        display("Loaded plugins", std::move(menu), focus);
    }

    using Directory = std::shared_ptr<const AromaPlugins::Files>;
    void files(const Snapshot &state, const Directory &list, int32_t focus = 0) const {
        MenuActions menu;
        menu.back   = [self = *this, state] { self.home(state); };
        menu.detail = "wiiu/environments/aroma/plugins";
        menu.hint   = !list->readable ? "Cannot read the full plugin directory" : list->truncated ? "Showing the first 128 plugin files"
                                                                                                  : "A file can be present while a plugin is off";
        for (const auto &name : list->names) {
            const auto row = menu.size();
            menu.add(name, [self = *this, state, list, row] {
                MenuActions info;
                info.back = [self, state, list, row] { self.files(state, list, row); };
                if (list->names[row].front() == '_') {
                    info.detail = "Skipped by Aroma during SD scan";
                    info.hint   = "The filename starts with an underscore";
                } else {
                    info.detail = "SD file · Activation unknown";
                    info.hint   = "Check active plugins inside Aroma";
                    info.add("Manage in Aroma", [self, back = info.back] { self.guide(back); });
                }
                info.add("Files on SD", info.back);
                self.display(list->names[row], std::move(info), 0);
            });
        }
        if (!menu.size()) menu.add("Aroma plugins", menu.back);
        display("Files on SD   ·   " + std::to_string(list->names.size()), std::move(menu), focus);
    }
};
