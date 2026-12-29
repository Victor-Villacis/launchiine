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
        const auto count = std::count_if(status.entries.begin(), status.entries.end(), [](const auto &plugin) {
            return plugin.name == "launchiine helper";
        });
        if (count > 1) return "Check duplicate Launchiine helpers";
        if (!count && status.loaded && status.entries.size() == *status.loaded) return "Enable Launchiine helper and restart";
        return nullptr;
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

    // Launchiine's WUT RPX and WPS put their ELF32 big-endian section
    // table in the first block. Reject a truncated copy before renaming
    // either file. This verifies extents, not the contents of the sections.
    inline bool sectionsFit(const unsigned char *data, size_t available, size_t fileSize) {
        auto half               = [data](size_t offset) -> uint32_t { return (uint32_t(data[offset]) << 8) | data[offset + 1]; };
        auto word               = [half](size_t offset) { return (half(offset) << 16) | half(offset + 2); };
        constexpr size_t header = 52, entry = 40;
        if (available < header || half(40) != header || half(46) != entry) return false;
        const size_t table = word(32), count = half(48);
        if (table < header || table > available || count < 2 || count > (available - table) / entry) return false;
        bool hasCode = false;
        for (size_t i = 1; i < count; ++i) {
            const size_t row = table + entry * i;
            const auto type  = word(row + 4);
            if (type == 0 || type == 8) continue; // NULL and NOBITS have no file payload.
            const size_t offset = word(row + 16), size = word(row + 20);
            if (!size) continue;
            if (offset < table + entry * count || offset > fileSize || size > fileSize - offset) return false;
            if (type == 1 && (word(row + 8) & 4)) hasCode = true;
        }
        return hasCode;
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
        if (!LauncherUpdate::validFile(menu, false, nullptr, sectionsFit)) return "Check men.rpx on SD";
        if (!LauncherUpdate::validFile(path + "/plugins/launchiine_helper.wps", true, nullptr, sectionsFit)) return "Check launchiine_helper.wps on SD";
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
