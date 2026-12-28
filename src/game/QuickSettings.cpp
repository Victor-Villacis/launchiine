#include "QuickSettings.h"
#include "TitleId.h"
#include "fs/FSUtils.h"
#include "utils/logger.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

namespace QuickSettings {
    namespace {
        constexpr const char *DIRECTORY = "fs:/vol/external01/wiiu/launchiine";
        constexpr const char *CURRENT   = "fs:/vol/external01/wiiu/launchiine/quick-settings.txt";
        constexpr const char *STAGED    = "fs:/vol/external01/wiiu/launchiine/quick-settings.tmp";
        constexpr const char *PREVIOUS  = "fs:/vol/external01/wiiu/launchiine/quick-settings.prev";
        constexpr size_t MAX_BYTES      = 2048;

        bool eligible(uint64_t id) {
            return isCatalogTitleId(id) || isHomebrewTitle(id);
        }

        std::string encode(const State &state) {
            std::string text = "quick-v1\nhints=";
            text += state.hints == Hints::Auto ? "auto\n" : state.hints == Hints::Always ? "always\n"
                                                                                         : "off\n";
            text += state.music ? "music=1\n" : "music=0\n";
            text += state.effects ? "effects=1\n" : "effects=0\n";
            text += state.motion ? "motion=1\n" : "motion=0\n";
            text += state.history ? "history=1\n" : "history=0\n";
            auto append = [&](const char *key, const std::vector<uint64_t> &ids) {
                for (auto id : ids) {
                    text += key;
                    text += '=';
                    text += titleIdText(id);
                    text += '\n';
                }
            };
            append("favorite", state.favorites);
            append("recent", state.recent);
            return text + "end\n";
        }

        bool consume(std::string_view &text, std::string_view prefix) {
            if (text.substr(0, prefix.size()) != prefix) {
                return false;
            }
            text.remove_prefix(prefix.size());
            return true;
        }

        bool readIds(std::string_view &text, std::string_view prefix, std::vector<uint64_t> &ids, size_t limit) {
            while (consume(text, prefix)) {
                if (text.size() < 17 || text[16] != '\n' || ids.size() >= limit) {
                    return false;
                }
                uint64_t id;
                const char *end   = text.data() + 16;
                const auto parsed = std::from_chars(text.data(), end, id, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != end || !eligible(id) ||
                    std::find(ids.begin(), ids.end(), id) != ids.end()) {
                    return false;
                }
                ids.push_back(id);
                text.remove_prefix(17);
            }
            return true;
        }

        // Require a complete v1 record. Automatic history updates must never
        // overwrite a future version, an unknown field or a truncated file.
        bool decode(std::string_view text, State &out) {
            State state;
            if (!consume(text, "quick-v1\nhints=")) {
                return false;
            }
            if (consume(text, "always\n")) {
                state.hints = Hints::Always;
            } else if (consume(text, "off\n")) {
                state.hints = Hints::Off;
            } else if (!consume(text, "auto\n")) {
                return false;
            }
            auto flag = [&](std::string_view key, bool &value) {
                if (!consume(text, key)) {
                    return false;
                }
                value = consume(text, "1\n");
                return value || consume(text, "0\n");
            };
            if (!flag("music=", state.music) || !flag("effects=", state.effects) || !flag("motion=", state.motion) ||
                !flag("history=", state.history) || !readIds(text, "favorite=", state.favorites, MAX_FAVORITES) ||
                !readIds(text, "recent=", state.recent, state.history ? MAX_RECENT : 0) || text != "end\n") {
                return false;
            }
            out = std::move(state);
            return true;
        }

        enum class File { Missing,
                          Present,
                          Failed };

        File read(const char *path, std::string &text) {
            uint8_t *bytes    = nullptr;
            uint32_t size     = 0;
            errno             = 0;
            const auto result = FSUtils::LoadFileToMem(path, &bytes, &size, MAX_BYTES);
            if (result <= 0 || !bytes) {
                return result == -1 && errno == ENOENT ? File::Missing : File::Failed;
            }
            const bool valid = size <= MAX_BYTES && size == static_cast<uint32_t>(result);
            if (valid) {
                text.assign(reinterpret_cast<const char *>(bytes), size);
            }
            free(bytes);
            return valid ? File::Present : File::Failed;
        }

        // On FAT, replacing an existing path with rename may fail. Keep the
        // old bytes reachable as .prev until the verified file is installed.
        bool replace(bool hasCurrent) {
            if (hasCurrent) {
                if ((remove(PREVIOUS) != 0 && errno != ENOENT) || rename(CURRENT, PREVIOUS) != 0) {
                    return false;
                }
            }
            if (rename(STAGED, CURRENT) != 0) {
                if (hasCurrent) {
                    rename(PREVIOUS, CURRENT);
                }
                return false;
            }
            if (remove(PREVIOUS) != 0 && errno != ENOENT) {
                DEBUG_FUNCTION_LINE("Quick settings saved, but the previous file could not be removed");
            }
            return true;
        }

        struct Store {
            State state;
            std::string original;
            bool writable;

            Store() {
                auto file = read(CURRENT, original);
                if (file == File::Missing) {
                    file = read(PREVIOUS, original);
                }
                writable = file == File::Missing || (file == File::Present && decode(original, state));
                if (!writable) {
                    DEBUG_FUNCTION_LINE("Quick settings unreadable or unsupported. Using defaults without writing.");
                }
            }

            bool save(State next) {
                if (!writable || !FSUtils::CreateSubfolder(DIRECTORY)) {
                    return false;
                }
                // Another editor, a card change or an I/O error must not turn
                // a stale session into an overwrite of the on-disk settings.
                std::string check;
                const auto primary = read(CURRENT, check);
                const auto file    = primary == File::Missing ? read(PREVIOUS, check) : primary;
                if (file == File::Failed || check != original) {
                    return false;
                }
                auto text = encode(next);
                if (text.size() > MAX_BYTES ||
                    FSUtils::saveBufferToFile(STAGED, text.data(), text.size()) != static_cast<int32_t>(text.size()) ||
                    read(STAGED, check) != File::Present || check != text || !replace(primary == File::Present)) {
                    remove(STAGED);
                    return false;
                }
                original = std::move(text);
                state    = std::move(next);
                return true;
            }
        };

        Store &store() {
            static Store instance;
            return instance;
        }

        template<typename T>
        bool set(T State::*field, T value) {
            if (get().*field == value) {
                return true;
            }
            auto next   = get();
            next.*field = value;
            return store().save(std::move(next));
        }
    } // namespace

    const State &get() {
        return store().state;
    }

    bool setHints(Hints value) {
        return (value == Hints::Auto || value == Hints::Always || value == Hints::Off) && set(&State::hints, value);
    }

    bool setMusic(bool enabled) { return set(&State::music, enabled); }
    bool setEffects(bool enabled) { return set(&State::effects, enabled); }
    bool setMotion(bool enabled) { return set(&State::motion, enabled); }

    bool setHistory(bool enabled) {
        if (get().history == enabled) {
            return true;
        }
        auto next    = get();
        next.history = enabled;
        if (!enabled) {
            next.recent.clear();
        }
        return store().save(std::move(next));
    }

    bool toggleFavorite(uint64_t id) {
        if (!eligible(id)) {
            return false;
        }
        auto next       = get();
        auto &ids       = next.favorites;
        const auto item = std::find(ids.begin(), ids.end(), id);
        if (item != ids.end()) {
            ids.erase(item);
        } else if (ids.size() < MAX_FAVORITES) {
            ids.push_back(id);
        } else {
            return false;
        }
        return store().save(std::move(next));
    }

    bool remember(uint64_t id) {
        if (!get().history) {
            return true;
        }
        if (!eligible(id)) {
            return false;
        }
        const auto &recent = get().recent;
        if (!recent.empty() && recent.front() == id) {
            return true;
        }
        auto next = get();
        auto &ids = next.recent;
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
        ids.insert(ids.begin(), id);
        if (ids.size() > MAX_RECENT) {
            ids.pop_back();
        }
        return store().save(std::move(next));
    }

    bool clearRecent() {
        return set(&State::recent, std::vector<uint64_t>{});
    }
} // namespace QuickSettings
