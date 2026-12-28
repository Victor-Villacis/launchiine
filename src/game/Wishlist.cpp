#include "Wishlist.h"
#include "Accounts.h"
#include "QuickSettings.h"
#include "TitleId.h"
#include "fs/FSUtils.h"
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace Wishlist {
    namespace {
        constexpr std::string_view HEADER = "wishlist-v1\n";
        constexpr std::string_view END    = "end\n";
        constexpr size_t MAX_KEY          = 48;
        constexpr size_t MAX_BYTES        = HEADER.size() + MAX_ENTRIES * (MAX_KEY + 1) + END.size();

        bool valid(std::string_view key) {
            if (key.size() < 3 || key.size() > MAX_KEY || key[1] != ':' ||
                (key[0] != 'U' && key[0] != 'W' && key[0] != 'T')) return false;
            return key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:._-", 2) == key.npos;
        }

        bool decode(std::string_view data, std::set<std::string> &out) {
            if (data.substr(0, HEADER.size()) != HEADER) return false;
            data.remove_prefix(HEADER.size());
            while (data != END) {
                auto end = data.find('\n');
                if (end == data.npos || out.size() == MAX_ENTRIES) return false;
                const auto key = data.substr(0, end);
                if (!valid(key) || !out.emplace(key).second) return false;
                data.remove_prefix(end + 1);
            }
            return true;
        }

        enum class File { Missing,
                          Present,
                          Failed };

        File read(const std::string &path, std::string &text) {
            uint8_t *bytes = nullptr;
            uint32_t size  = 0;
            errno          = 0;
            const auto n   = FSUtils::LoadFileToMem(path.c_str(), &bytes, &size, MAX_BYTES);
            if (n <= 0 || !bytes) return n == -1 && errno == ENOENT ? File::Missing : File::Failed;
            const bool complete = size <= MAX_BYTES && static_cast<uint32_t>(n) == size;
            if (complete) text.assign(reinterpret_cast<const char *>(bytes), size);
            free(bytes);
            return complete ? File::Present : File::Failed;
        }

        std::string sibling(const std::string &path, const char *suffix) {
            return path.substr(0, path.rfind('.')) + suffix;
        }
    } // namespace

    std::string profilePath() {
        std::string folder = "fs:/vol/external01/wiiu/launchiine";
        if (QuickSettings::personal()) {
            const auto id = Accounts::currentPersistentId();
            if (!id || id == UINT32_MAX) return {};
            folder += "/profiles/" + titleIdText(id).substr(8);
        } else if (!QuickSettings::usesSharedStore()) {
            return {};
        }
        return folder + "/wishlist.txt";
    }

    bool Store::load(const std::string &path) {
        entries.clear();
        current.clear();
        original.clear();
        if (path.empty() || path != profilePath()) return false;
        auto file = read(path, original);
        if (file == File::Missing) file = read(sibling(path, ".prev"), original);
        if (file == File::Failed || (file == File::Present && !decode(original, entries))) {
            entries.clear();
            return false;
        }
        current = path;
        return true;
    }

    bool Store::toggle(const std::string &key, const std::string &profile) {
        if (current.empty() || current != profile || !valid(key)) return false;
        const bool removing = entries.count(key) != 0;
        if (!removing && entries.size() >= MAX_ENTRIES) return false;

        // Keep keys that are absent from a refreshed catalog. Recheck the
        // loaded generation before writing so a stale screen cannot replace it.
        const auto previous = sibling(current, ".prev");
        const auto staged   = sibling(current, ".tmp");
        std::string check;
        const auto primary = read(current, check);
        const auto file    = primary == File::Missing ? read(previous, check) : primary;
        if (file == File::Failed || check != original || !FSUtils::CreateSubfolder(current.substr(0, current.rfind('/')).c_str())) return false;

        std::string next(HEADER);
        for (const auto &entry : entries) {
            if (entry != key) next.append(entry).push_back('\n');
        }
        if (!removing) next.append(key).push_back('\n');
        next.append(END);
        if (FSUtils::saveBufferToFile(staged.c_str(), next.data(), next.size()) != static_cast<int32_t>(next.size()) ||
            read(staged, check) != File::Present || check != next) {
            remove(staged.c_str());
            return false;
        }

        // FAT may reject rename over an existing file. Only a missing primary
        // can recover from .prev, including a failed rename during rollback.
        if (primary == File::Present && ((remove(previous.c_str()) != 0 && errno != ENOENT) ||
                                         rename(current.c_str(), previous.c_str()) != 0)) {
            remove(staged.c_str());
            return false;
        }
        if (rename(staged.c_str(), current.c_str()) != 0) {
            if (primary == File::Present) rename(previous.c_str(), current.c_str());
            remove(staged.c_str());
            return false;
        }
        remove(previous.c_str());
        original = std::move(next);
        if (removing) entries.erase(key);
        else
            entries.insert(key);
        return true;
    }
} // namespace Wishlist
