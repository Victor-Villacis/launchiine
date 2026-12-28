#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace PackageCheck {
    enum class State { Missing,
                       Unreadable,
                       Different,
                       Present };

    // One directory immediately under install/. Reject aliases such as a
    // trailing dot or space before FAT normalizes the requested component.
    inline bool validFolder(std::string_view folder) {
        if (folder.empty() || folder.size() > 255 || folder.front() == '.' || folder.back() == '.' || folder.back() == ' ') return false;
        if (folder.find_first_of("/\\:\"*?<>|") != std::string_view::npos) return false;
        for (unsigned char c : folder) {
            if (c < 32 || c == 127) return false;
        }
        return true;
    }

    // A matching metadata ID says nothing about the remaining package files.
    // Never interpret a base game and an update as the same title.
    inline State check(const std::string &folder, uint64_t expected) {
        if (!expected || !validFolder(folder)) return State::Unreadable;
        const auto path = "fs:/vol/external01/install/" + folder + "/title.tmd";
        errno           = 0;
        auto *file      = std::fopen(path.c_str(), "rb");
        if (!file) return errno == ENOENT ? State::Missing : State::Unreadable;

        // Wii U metadata holds the big-endian title ID at byte 0x18c.
        // Reserve an entire aligned block for the console filesystem.
        alignas(64) uint8_t block[64]{};
        const bool ok = std::fseek(file, 0x18c, SEEK_SET) == 0 && std::fread(block, 1, 8, file) == 8;
        if (std::fclose(file) != 0 || !ok) return State::Unreadable;
        uint64_t found = 0;
        for (unsigned i = 0; i < 8; ++i) found = (found << 8) | block[i];
        if (!found) return State::Unreadable;
        return found == expected ? State::Present : State::Different;
    }
} // namespace PackageCheck
