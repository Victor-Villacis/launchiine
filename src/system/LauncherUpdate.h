#pragma once

#include <array>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <utility>
#include <zlib.h>

// Offline installation of the pair prepared by tools/prepare_update.py.
// The Mac authenticates the release over HTTPS. CRCs here catch transfer
// damage only. Never accept an executable path supplied by the manifest.
namespace LauncherUpdate {
    struct Asset {
        uint32_t size = 0, crc = 0;
    };
    struct Package {
        std::string version;
        Asset menu, plugin;
        std::string manifest;
    };

    inline bool parse(const std::string &bytes, Package &out) {
        if (bytes.size() > 128) return false;
        std::string_view view(bytes);
        auto field = [&](char delim) {
            const auto end = view.find(delim);
            if (end == view.npos) return std::string_view{};
            const auto token = view.substr(0, end);
            view.remove_prefix(end + 1);
            return token;
        };
        auto number = [](std::string_view token, uint32_t &n, int base) {
            if (token.empty() || (base == 10 && token.size() > 1 && token[0] == '0')) return false;
            const auto end = token.data() + token.size();
            auto r         = std::from_chars(token.data(), end, n, base);
            return r.ec == std::errc{} && r.ptr == end;
        };
        if (field('\n') != "launchiine-v1" || view.empty() || view.front() != 'v') return false;
        view.remove_prefix(1);
        Package package;
        package.version = "v";
        for (int i = 0; i < 3; ++i) {
            auto part = field(i == 2 ? '\n' : '.');
            uint32_t value;
            if (part.size() > 5 || !number(part, value, 10)) return false;
            if (i) package.version += '.';
            package.version += part;
        }
        auto asset = [&](Asset &data, uint32_t limit) {
            if (!number(field(' '), data.size, 10) || data.size < 1024 || data.size > limit) return false;
            const auto crc = field('\n');
            return crc.size() == 8 && number(crc, data.crc, 16);
        };
        if (!asset(package.menu, 16 << 20) || !asset(package.plugin, 2 << 20) || !view.empty()) return false;
        package.manifest = bytes;
        out              = std::move(package);
        return true;
    }

    enum class Result { Applied,
                        Changed,
                        Blocked,
                        Invalid,
                        Restored,
                        Interrupted };

    inline bool absent(const std::string &path) {
        struct stat st {};
        return stat(path.c_str(), &st) != 0 && errno == ENOENT;
    }

    using HeaderCheck = bool (*)(const unsigned char *, size_t, size_t);

    inline bool validFile(const std::string &path, bool plugin, const Asset *expect = nullptr, HeaderCheck check = nullptr) {
        struct stat st {};
        if (stat(path.c_str(), &st) || !S_ISREG(st.st_mode) || st.st_size < 1024 ||
            st.st_size > (plugin ? 2 << 20 : 16 << 20) || (expect && st.st_size != expect->size)) return false;
        auto *file = fopen(path.c_str(), "rb");
        if (!file) return false;
        std::array<unsigned char, 8192> block;
        const auto size = fread(block.data(), 1, block.size(), file);
        bool valid      = size >= 20 && !memcmp(block.data(), "\x7f"
                                                                   "ELF\x01\x02\x01\xca\xfe",
                                                9) &&
                     !memcmp(block.data() + 9, plugin ? "PL" : "\0\0", 2) && !memcmp(block.data() + 16, "\xfe\x01\x00\x14", 4);
        if (valid && check) valid = check(block.data(), size, st.st_size);
        if (valid && expect) {
            auto sum     = crc32(0, block.data(), size);
            size_t bytes = size;
            while (bytes <= expect->size) {
                const auto count = fread(block.data(), 1, block.size(), file);
                if (!count) break;
                sum = crc32(sum, block.data(), count);
                bytes += count;
            }
            valid = sum == expect->crc && bytes == expect->size && feof(file);
        }
        valid = !ferror(file) && valid;
        return fclose(file) == 0 && valid;
    }

    struct Installation {
        std::string root = "fs:/vol/external01/wiiu";
        std::string directory() const { return root + "/launchiine/update/"; }

        bool hasPrevious() const {
            return !absent(directory() + "previous.rpx") || !absent(directory() + "previous.wps");
        }

        // A recovery marker may be mid-transfer or unreadable. Only enable
        // the updater when all three paths are confirmed absent.
        bool hasRecoveryMarker() const {
            return !absent(root + "/launchiine/safe-mode.txt") || !absent(root + "/launchiine/restore-men.txt") ||
                   !absent(root + "/environments/aroma/men.rpx.launchiine-off");
        }

        bool read(Package &package) const {
            auto *file = fopen((directory() + "manifest.txt").c_str(), "rb");
            if (!file) return false;
            char bytes[129];
            const auto count = fread(bytes, 1, sizeof(bytes), file);
            const bool valid = !ferror(file) && feof(file);
            return fclose(file) == 0 && valid && parse(std::string(bytes, count), package);
        }

        // All destinations must be free. Move the existing menu aside first,
        // activate its replacement last. The previous pair remains on SD.
        template<class Move>
        Result install(const Package &approved, Move move) const {
            Package package;
            if (!read(package) || package.manifest != approved.manifest) return Result::Changed;
            const auto stage     = directory();
            const auto aroma     = root + "/environments/aroma/";
            const auto menu      = aroma + "men.rpx";
            const auto plugin    = aroma + "plugins/launchiine_helper.wps";
            const auto oldMenu   = stage + "previous.rpx";
            const auto oldPlugin = stage + "previous.wps";
            if (hasPrevious() || !validFile(menu, false) || !validFile(plugin, true)) return Result::Blocked;
            if (!validFile(stage + "men.rpx", false, &package.menu) ||
                !validFile(stage + "launchiine_helper.wps", true, &package.plugin)) return Result::Invalid;
            // Recheck after the potentially slow CRC scan, before any moves.
            if (hasRecoveryMarker()) return Result::Blocked;
            const std::pair<std::string, std::string> steps[] = {
                    {menu, oldMenu},
                    {plugin, oldPlugin},
                    {stage + "launchiine_helper.wps", plugin},
                    {stage + "men.rpx", menu}};
            size_t completed = 0;
            auto rollback    = [&] {
                while (completed) {
                    const auto &[src, dest] = steps[--completed];
                    if (!absent(src) || move(dest.c_str(), src.c_str()) != 0) return Result::Interrupted;
                }
                return Result::Restored;
            };
            for (const auto &[from, to] : steps) {
                if (!absent(to) || move(from.c_str(), to.c_str()) != 0) return rollback();
                ++completed;
            }
            if (!validFile(menu, false, &package.menu) || !validFile(plugin, true, &package.plugin)) return rollback();
            return Result::Applied;
        }
    };
} // namespace LauncherUpdate
