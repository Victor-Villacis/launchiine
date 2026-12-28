#include "system/LauncherUpdate.h"
#include "MainWindow.h"
#include "common/common.h"
#include "system/StartupHealth.h"

void MainWindow::openLauncherUpdates() {
    using namespace LauncherUpdate;
    MenuActions menu;
    menu.back   = [this] { openSystemDashboard(); };
    menu.detail = "Running " LAUNCHIINE_VERSION "   ·   Local update";
    menu.hint   = "Stage a verified pair with prepare_update.py";
    const Installation app;
    Package next;
    if (StartupHealth::session().recovering()) {
        menu.hint = "Updates disabled during recovery";
    } else if (app.hasRecoveryMarker()) {
        menu.hint = "Check recovery markers before updating";
    } else if (app.hasPrevious()) {
        menu.hint = "Check previous files in launchiine/update";
    } else if (app.read(next)) {
        menu.detail = "Running " LAUNCHIINE_VERSION "   ·   Staged " + next.version;
        menu.hint   = "Only use files you prepared from our release";
        menu.add("Review staged update", [this, next] {
            MenuActions confirm;
            confirm.detail = "Replace both Aroma files on this SD?";
            confirm.hint   = "Keep power on. Previous pair will be saved.";
            confirm.back   = [this] { openLauncherUpdates(); };
            confirm.add("Verify and apply " + next.version, [this, next] {
                const auto result = Installation{}.install(next, std::rename);
                MenuActions status;
                switch (result) {
                    case Result::Applied:
                        status.detail = next.version + " installed · power off and restart";
                        status.hint   = "Old pair saved in launchiine/update";
                        break;
                    case Result::Blocked:
                        status.detail = "Check active files and recovery markers";
                        break;
                    case Result::Restored:
                        status.detail = "Update failed · original files in place";
                        break;
                    case Result::Interrupted:
                        status.detail = "Update interrupted · check files on Mac";
                        status.hint   = "Keep the contents of launchiine/update";
                        break;
                    case Result::Invalid:
                    case Result::Changed:
                        status.detail = "Package changed or failed verification";
                        break;
                }
                status.back = [this] { openSystemDashboard(); };
                status.add("System dashboard", status.back);
                openListMenu("Launchiine update", std::move(status));
            });
            confirm.add("Cancel", confirm.back);
            openListMenu("Install " + next.version + "?", std::move(confirm), 1);
        });
    } else if (!absent(app.directory() + "manifest.txt")) {
        menu.hint = "Invalid update manifest · stage the release again";
    }
    menu.add("Check staged files again", [this] { openLauncherUpdates(); });
    openListMenu("Launchiine updates", std::move(menu));
}
