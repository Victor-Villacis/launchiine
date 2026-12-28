#include "MainWindow.h"
#include "game/GameProfiles.h"
#include "system/Controllers.h"
#include "system/StartupHealth.h"

void MainWindow::chooseControllerProfile(std::string key, const std::string &name, MenuActions::Action back) {
    if (StartupHealth::session().recovering() || !gameProfiles.select()) {
        showNotice("Controller profiles unavailable");
        return back();
    }
    Controllers::refresh();
    MenuActions menu;
    menu.back    = back;
    auto current = gameProfiles.get(key);
    menu.detail  = name;
    menu.hint    = current.empty() ? "Check the selected pad before launch" : "Current · " + GameProfiles::model(current);
    auto save    = [this, key, back](const std::string &value) {
        bool ok = gameProfiles.set(key, value);
        back();
        showNotice(!ok ? "Could not save controller profile" : value.empty() ? "Controller check off"
                                                                                : "Controller check saved");
    };
    menu.add("Any controller", [save] { save({}); });
    for (int channel = -1; channel < 4; ++channel) {
        const auto &device = Controllers::get(channel);
        auto signature     = GameProfiles::describe(device);
        if (signature.empty()) continue;
        auto label = (channel < 0 ? device.name : "P" + std::to_string(channel + 1) + "  " + device.name) + "   ·   A = " + device.key(Controllers::Button::A) + "   B = " + device.key(Controllers::Button::B);
        menu.add(label, [this, channel, signature, save, name, key, back] {
            Controllers::refresh();
            if (GameProfiles::describe(Controllers::get(channel)) != signature) {
                chooseControllerProfile(key, name, back);
                return showNotice("Controller changed. Select it again.");
            }
            save(signature);
        });
    }
    openListMenu("Controller profile", std::move(menu));
}

void MainWindow::checkControllerProfile(const std::string &key, MenuActions::Action start, MenuActions::Action back) {
    if (!gameProfiles.select()) return start();
    auto desired = gameProfiles.get(key);
    if (desired.empty()) return start();
    Controllers::refresh();
    bool changed = false;
    for (int channel = -1; channel < 4; ++channel) {
        const auto signature = GameProfiles::describe(Controllers::get(channel));
        if (signature == desired) return start();
        if (!signature.empty() && GameProfiles::model(signature) == GameProfiles::model(desired)) changed = true;
    }
    MenuActions menu;
    menu.detail = GameProfiles::model(desired);
    menu.hint   = changed ? "Button labels or mapping source changed" : "Preferred controller disconnected";
    menu.back   = back;
    menu.add("Cancel", back);
    menu.add("Check again", [this, key, start, back] { checkControllerProfile(key, start, back); });
    menu.add("Controller Center", [this, key, start, back] {
        openControllerCenter([this, key, start, back] {
            // Back from pairing must never implicitly start a game.
            MenuActions resume;
            resume.back   = back;
            resume.detail = GameProfiles::model(gameProfiles.get(key));
            resume.add("Cancel", back);
            resume.add("Check again", [this, key, start, back] { checkControllerProfile(key, start, back); });
            openListMenu("Controller check", std::move(resume));
        });
    });
    menu.add("Continue once", start);
    openListMenu("Controller check", std::move(menu));
}
