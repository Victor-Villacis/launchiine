#include "GameProfiles.h"
#include "Wishlist.h"
#include "fs/FSUtils.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <zlib.h>

namespace GameProfiles {
    namespace {
        constexpr size_t LIMIT = 256 * 1024;
        constexpr size_t ROWS  = 2048;
        std::string activePath() {
            auto path = Wishlist::profilePath();
            if (path.empty()) return {};
            return path.substr(0, path.rfind('/') + 1) + "game-profiles.tsv";
        }

        bool validKey(const std::string &k) {
            if (k.size() < 3 || k.size() > 18 || k[1] != ':') return false;
            if (k[0] == 'P') return k.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789", 2) == k.npos;
            return (k[0] == 'T' || k[0] == 'R' || k[0] == 'A') && k.size() == 18 &&
                   k.find_first_not_of("0123456789ABCDEF", 2) == k.npos;
        }

        bool validValue(const std::string &v) {
            if (v.empty() || v.size() > 192) return false;
            for (unsigned char c : v)
                if (c < 32 || c > 126) return false;
            return true;
        }

        bool readFile(const std::string &path, std::string &bytes) {
            bytes.clear();
            uint8_t *raw  = nullptr;
            uint32_t size = 0;
            errno         = 0;
            auto count    = FSUtils::LoadFileToMem(path.c_str(), &raw, &size, LIMIT);
            std::unique_ptr<uint8_t, decltype(&free)> data(raw, free);
            if (count == -1 && errno == ENOENT) return true;
            if (count <= 0 || !data || static_cast<uint32_t>(count) != size || size > LIMIT) return false;
            bytes.assign(reinterpret_cast<const char *>(data.get()), size);
            return true;
        }

        std::string header(const std::string &body) {
            char out[32];
            std::snprintf(out, sizeof(out), "LGP1\t%08X\n", unsigned(crc32(0, reinterpret_cast<const Bytef *>(body.data()), body.size())));
            return out;
        }
    } // namespace

    std::string describe(const Controllers::Device &device) {
        if (!device.connected || device.name.empty()) return {};
        auto result = device.name + "|" + device.source;
        for (auto key : device.labels) result += std::string("|") + (key ? key : "?");
        return result;
    }

    std::string model(const std::string &profile) { return profile.substr(0, profile.find('|')); }

    bool Store::select() {
        auto next = activePath();
        if (path == next && writable) return true;
        path     = std::move(next);
        writable = false;
        settings.clear();
        if (path.empty() || !readFile(path, original)) return false;
        if (original.empty() && !readFile(path + ".prev", original)) return false;
        if (!original.empty()) {
            const auto start = original.find('\n');
            if (start != 13 || header(original.substr(start + 1)) != original.substr(0, start + 1)) return false;
            for (auto pos = start + 1; pos < original.size();) {
                auto end = original.find('\n', pos);
                auto tab = original.find('\t', pos);
                if (end == original.npos || tab >= end || settings.size() >= ROWS) return false;
                auto key = original.substr(pos, tab - pos), value = original.substr(tab + 1, end - tab - 1);
                if (!validKey(key) || !validValue(value) || !settings.emplace(key, value).second) return false;
                pos = end + 1;
            }
        }
        writable = true;
        return true;
    }

    std::string Store::get(const std::string &key) const {
        const auto it = settings.find(key);
        return writable && it != settings.end() ? it->second : std::string{};
    }

    bool Store::set(const std::string &key, const std::string &value) {
        if (!writable || path != activePath() || !validKey(key) || (!value.empty() && !validValue(value))) return false;
        auto next = settings;
        if (value.empty()) next.erase(key);
        else
            next[key] = value;
        if (next.size() > ROWS) return false;
        std::string body;
        for (const auto &pair : next) body += pair.first + "\t" + pair.second + "\n";
        auto data = header(body) + body;
        if (data.size() > LIMIT) return false;
        const auto staged = path + ".tmp", previous = path + ".prev";
        std::string check;
        if (!readFile(path, check)) return false;
        const bool primary = !check.empty();
        if ((!primary && !readFile(previous, check)) || check != original) {
            writable = false;
            return false;
        }
        if (!FSUtils::CreateSubfolder(path.substr(0, path.rfind('/')).c_str())) return false;
        if (FSUtils::saveBufferToFile(staged.c_str(), data.data(), data.size()) != int32_t(data.size()) ||
            !readFile(staged, check) || check != data) {
            remove(staged.c_str());
            return false;
        }
        if (primary && ((remove(previous.c_str()) != 0 && errno != ENOENT) || rename(path.c_str(), previous.c_str()) != 0)) {
            remove(staged.c_str());
            return false;
        }
        if (rename(staged.c_str(), path.c_str()) != 0) {
            if (primary) rename(previous.c_str(), path.c_str());
            remove(staged.c_str());
            return false;
        }
        remove(previous.c_str());
        original = std::move(data);
        settings = std::move(next);
        return true;
    }
} // namespace GameProfiles
