#pragma once

#include "../../helper_plugin/src/RestoreMenu.h"
#include "AromaPlugins.h"
#include "LauncherUpdate.h"
#include "StartupFile.h"
#include "fs/FileIO.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <string>

namespace MenuFallback {
    constexpr const char *ROOT   = "fs:/vol/external01/wiiu/environments/";
    constexpr const char *MARKER = "fs:/vol/external01/wiiu/launchiine/restore-men.txt";

    // A plugin file can be present while disabled. Only a complete list
    // establishes absence. Older WUPS backends may expose no metadata API.
    inline const char *helperError(const AromaPlugins::Status &status) {
        if (status.reload.value_or(false)) return "Restart after plugin changes, then retry";
        if (!status.loaded || status.entries.size() != *status.loaded) return nullptr;
        const auto count = std::count_if(status.entries.begin(), status.entries.end(), [](const auto &plugin) {
            return plugin.name == "launchiine helper";
        });
        if (count == 0) return "Enable Launchiine helper and restart";
        return count == 1 ? nullptr : "Check duplicate Launchiine helpers";
    }

    // Never prefer aroma by filename alone. Renaming the wrong menu
    // would relaunch the current one and disable an unrelated environment.
    inline std::string environment() {
        DIR *dir = opendir(ROOT);
        if (!dir) return {};
        std::string found;
        for (;;) {
            errno             = 0;
            const auto *entry = readdir(dir);
            if (!entry) {
                if (errno) found.clear();
                break;
            }
            if (entry->d_type == DT_REG || !RestoreMenu::validEnvironment(entry->d_name)) continue;
            const auto path = std::string(ROOT) + entry->d_name;
            struct stat st {};
            if (stat((path + "/men.rpx").c_str(), &st)) {
                if (errno == ENOENT || errno == ENOTDIR) continue;
                found.clear();
                break;
            }
            if (!found.empty() || !S_ISREG(st.st_mode)) {
                found.clear();
                break;
            }
            found = path;
        }
        return closedir(dir) == 0 ? found : std::string{};
    }

    inline bool matches(const std::string &record) {
        auto *file = std::fopen(MARKER, "rb");
        if (!file) return false;
        char bytes[1024];
        const auto n  = std::fread(bytes, 1, sizeof(bytes), file);
        const bool ok = !std::ferror(file) && std::feof(file) && n == record.size() && !record.compare(0, n, bytes, n);
        return std::fclose(file) == 0 && ok;
    }

    // Write exactly the helper's two-line format. Avoid truncating a
    // pre-existing handoff and check the closed file before hiding the RPX.
    inline std::string prepare() {
        using LauncherUpdate::absent;
        const auto path = environment();
        if (path.empty()) return "Check for missing or multiple menus on SD";
        const auto menu = path + "/men.rpx";
        const auto off  = menu + ".launchiine-off";
        if (!absent(off) || !absent(MARKER)) return "Check the previous menu restore on SD";
        if (!LauncherUpdate::validFile(menu, false)) return "Check men.rpx on SD";
        if (!LauncherUpdate::validFile(path + "/plugins/launchiine_helper.wps", true)) return "Check launchiine_helper.wps on SD";
        if (auto error = helperError(AromaPlugins::status())) return error;
        const auto record = off + "\n" + menu + "\n";
        if (record.size() >= 1024 || !FileIO::ensureDirectory("fs:/vol/external01/wiiu/launchiine")) return "Check the menu restore folder on SD";
        const int fd = StartupFile::create(MARKER);
        if (fd < 0) return "Could not create the menu restore file";
        const auto count = write(fd, record.data(), record.size());
        if (close(fd) || count != static_cast<ssize_t>(record.size()) || !matches(record)) {
            std::remove(MARKER);
            return "Could not verify the menu restore file";
        }
        if (!absent(off) || std::rename(menu.c_str(), off.c_str())) {
            std::remove(MARKER);
            return "Could not rename men.rpx";
        }
        return {};
    }
} // namespace MenuFallback
