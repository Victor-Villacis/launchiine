#include "QuickSettings.h"
#include "TitleId.h"
#include "fs/FSUtils.h"
#include "utils/logger.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace QuickSettings {
    namespace {
        constexpr const char *DIRECTORY = "fs:/vol/external01/wiiu/launchiine";
        constexpr size_t MAX_BYTES      = 2048 + std::string_view("residents=heroes\nworld=courtyard\n").size();

        // Omit default choices so older profiles keep their original format.
        constexpr std::pair<Plaza, std::string_view> PLAZA_MODES[] = {
                {Plaza::Background, "plaza=background\n"},
                {Plaza::Companion, "plaza=companion\n"},
                {Plaza::Both, "plaza=both\n"},
                {Plaza::Gallery, "plaza=gallery\n"}};

        constexpr std::pair<Residents, std::string_view> CASTS[] = {
                {Residents::Heroes, "residents=heroes\n"},
                {Residents::Mixed, "residents=mixed\n"},
                {Residents::Custom, "residents=custom\n"}};

        constexpr std::pair<World, std::string_view> WORLDS[] = {
                {World::Courtyard, "world=courtyard\n"},
                {World::Market, "world=market\n"},
                {World::Sky, "world=sky\n"},
                {World::Night, "world=night\n"}};

        bool eligible(uint64_t id) {
            return isCatalogTitleId(id) || isHomebrewTitle(id);
        }

        // Persist a single UTF-8 line. Validate bytes independently of the
        // system locale, including when a card was edited on another device.
        bool validPin(std::string_view text) {
            if (text.empty() || text.size() > MAX_PIN_BYTES) return false;
            for (size_t i = 0; i < text.size();) {
                const uint8_t lead = text[i++];
                if (lead < 0x80) {
                    if (lead < 0x20 || lead == 0x7F) return false;
                    continue;
                }
                if (lead < 0xC2 || lead > 0xF4) return false;
                const size_t count = lead < 0xE0 ? 1 : lead < 0xF0 ? 2
                                                                   : 3;
                if (text.size() - i < count) return false;
                uint32_t cp = lead & (0x3F >> count);
                for (size_t n = 0; n < count; ++n) {
                    const uint8_t byte = text[i++];
                    if ((byte & 0xC0) != 0x80) return false;
                    cp = (cp << 6) | (byte & 0x3F);
                }
                if ((count == 2 && cp < 0x800) || (count == 3 && cp < 0x10000) ||
                    (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF ||
                    cp < 0xA0 || cp == 0x2028 || cp == 0x2029) return false;
            }
            return true;
        }

        std::string encode(const State &state) {
            // Keep files with the original defaults readable by earlier builds.
            const bool pinned = !state.pinnedSearch.empty();
            unsigned version  = 1;
            if (state.layout != Layout::Classic || state.firstRow != FirstRow::Favorites) version = 2;
            if (pinned) version = 3;
            if (state.ultraFast) version = 4;
            if (state.plaza != Plaza::Off) version = 5;
            if (state.residents != Residents::Visitors) version = 6;
            if (state.world != World::Automatic) version = 7;
            std::string text = "quick-v" + std::to_string(version) + "\n";
            if (version >= 2) {
                text += "layout=";
                text += state.layout == Layout::Classic ? "classic\n" : state.layout == Layout::Rows ? "rows\n"
                                                                                                     : "covers\n";
                text += "first=";
                text += state.firstRow == FirstRow::Favorites ? "favorites\n" : state.firstRow == FirstRow::Recent ? "recent\n"
                                                                                                                   : "library\n";
            }
            const auto appendChoice = [&](const auto &choices, auto selected) {
                for (const auto &[choice, line] : choices) {
                    if (choice == selected) text += line;
                }
            };
            appendChoice(PLAZA_MODES, state.plaza);
            appendChoice(CASTS, state.residents);
            appendChoice(WORLDS, state.world);
            if (state.ultraFast) text += "fast=1\n";
            if (pinned) text += "pin=" + state.pinnedSearch + "\n";
            text += "hints=";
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

        // Require a complete record. Automatic history updates must never
        // overwrite a future version, an unknown field or a truncated file.
        bool decode(std::string_view text, State &out) {
            State state;
            if (!consume(text, "quick-v") || text.size() < 2 || text[0] < '1' || text[0] > '7' || text[1] != '\n') return false;
            const int version = text[0] - '0';
            text.remove_prefix(2);
            if (version >= 2) {
                if (!consume(text, "layout=")) return false;
                if (consume(text, "rows\n")) state.layout = Layout::Rows;
                else if (consume(text, "covers\n"))
                    state.layout = Layout::Covers;
                else if (!consume(text, "classic\n"))
                    return false;
                if (consume(text, "first=recent\n")) state.firstRow = FirstRow::Recent;
                else if (consume(text, "first=library\n"))
                    state.firstRow = FirstRow::Library;
                else if (!consume(text, "first=favorites\n"))
                    return false;
            }
            // The choice that defines the record version is required. Earlier
            // choices may be absent when their defaults are still in use.
            const auto readChoice = [&](int introduced, const auto &choices, auto &selected) {
                if (version < introduced) return true;
                for (const auto &[choice, line] : choices) {
                    if (consume(text, line)) {
                        selected = choice;
                        return true;
                    }
                }
                return version != introduced;
            };
            if (!readChoice(5, PLAZA_MODES, state.plaza) || !readChoice(6, CASTS, state.residents) ||
                !readChoice(7, WORLDS, state.world)) return false;
            state.ultraFast = version >= 4 && consume(text, "fast=1\n");
            if (version == 4 && !state.ultraFast) return false;
            const bool pinned = version >= 3 && consume(text, "pin=");
            if (version == 3 && !pinned) return false;
            if (pinned) {
                const auto end = text.find('\n');
                if (end == text.npos || !validPin(text.substr(0, end))) return false;
                state.pinnedSearch.assign(text.data(), end);
                text.remove_prefix(end + 1);
            }
            if (!consume(text, "hints=")) {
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
            // Earlier files can still pin Recent while history is disabled.
            if (!state.history && state.firstRow == FirstRow::Recent) state.firstRow = FirstRow::Favorites;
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

        struct Store {
            State state;
            std::string directory, current, staged, previous, original;
            bool profile, writable, active = false, fallback = false;

            struct Recovery {};
            explicit Store(Recovery) : profile(false), writable(false) {
                state.music = state.effects = state.motion = state.history = false;
            }

            explicit Store(uint32_t user = 0) : directory(DIRECTORY), profile(user != 0) {
                if (profile) directory += "/profiles/" + titleIdText(user).substr(8);
                current   = directory + "/quick-settings.txt";
                staged    = directory + "/quick-settings.tmp";
                previous  = directory + "/quick-settings.prev";
                auto file = read(current.c_str(), original);
                // Missing primary means a FAT swap may have been interrupted.
                // A bad primary instead belongs to the user or a newer build.
                // Never replace it automatically, even after a game launch.
                const bool missing = file == File::Missing;
                if (missing) file = read(previous.c_str(), original);
                writable = file == File::Missing || (file == File::Present && load(original));
                if (!writable) {
                    std::string backup;
                    // load() only sets active for a complete opt-in header.
                    // If a personal file is unreadable or its header was torn,
                    // an older profile must not bring private history back.
                    const bool canRecover = !profile || active;
                    if (!missing && canRecover && read(previous.c_str(), backup) == File::Present && load(backup)) {
                        // Do not expose an inactive personal library.
                        if (!profile || active) fallback = true;
                        else
                            state = State{};
                    }
                    DEBUG_FUNCTION_LINE("Quick settings read-only. Previous settings active: %d", (int) fallback);
                }
            }

            bool load(std::string_view text) {
                if (profile) {
                    // Keep opt-in and the corresponding data in a single verified swap.
                    active = consume(text, "personal=1\n");
                    if (!active && !consume(text, "personal=0\n")) return false;
                }
                return decode(text, state);
            }

            // On FAT, replacing an existing path with rename may fail. Keep the
            // old bytes reachable as .prev until the verified file is installed.
            bool replace(bool hasCurrent, bool retainPrevious) {
                if (hasCurrent) {
                    if ((remove(previous.c_str()) != 0 && errno != ENOENT) || rename(current.c_str(), previous.c_str()) != 0) {
                        return false;
                    }
                }
                if (rename(staged.c_str(), current.c_str()) != 0) {
                    if (hasCurrent) {
                        rename(previous.c_str(), current.c_str());
                    }
                    return false;
                }
                if (!retainPrevious && remove(previous.c_str()) != 0 && errno != ENOENT) {
                    // A successful privacy change must not leave an automatic
                    // fallback containing the old profile, pin or launch history.
                    // Move the new file back to staging for the caller to discard.
                    // If restoration fails, .prev is still the last accepted file.
                    if (rename(current.c_str(), staged.c_str()) != 0) {
                        DEBUG_FUNCTION_LINE("Quick settings rollback failed. Preserving both files.");
                    } else if (hasCurrent && rename(previous.c_str(), current.c_str()) != 0) {
                        DEBUG_FUNCTION_LINE("Quick settings rollback left the original in .prev");
                    }
                    return false;
                }
                return true;
            }

            bool save(State next) {
                return save(std::move(next), active);
            }

            bool save(State next, bool enabled) {
                if (!writable || !FSUtils::CreateSubfolder(directory.c_str())) {
                    return false;
                }
                // Another editor, a card change or an I/O error must not turn
                // a stale session into an overwrite of the on-disk settings.
                std::string check;
                const auto primary = read(current.c_str(), check);
                const auto file    = primary == File::Missing ? read(previous.c_str(), check) : primary;
                if (file == File::Failed || check != original) {
                    return false;
                }
                auto text = encode(next);
                if (profile) text.insert(0, enabled ? "personal=1\n" : "personal=0\n");
                // Retain one known-good version without copying the file.
                // A profile switch, cleared history or removed pin must not
                // leave that information in an automatic fallback.
                const bool retain = enabled == active && (state.recent.empty() || !next.recent.empty()) &&
                                    (state.pinnedSearch.empty() || state.pinnedSearch == next.pinnedSearch) &&
                                    state.history == next.history;
                if (text.size() > MAX_BYTES ||
                    FSUtils::saveBufferToFile(staged.c_str(), text.data(), text.size()) != static_cast<int32_t>(text.size()) ||
                    read(staged.c_str(), check) != File::Present || check != text || !replace(primary == File::Present, retain)) {
                    remove(staged.c_str());
                    return false;
                }
                active   = enabled;
                original = std::move(text);
                state    = std::move(next);
                return true;
            }
        };

        std::optional<Store> player;

        Store &store() {
            // A broken personal file must not redirect history into the shared file.
            if (player && (player->active || !player->writable)) return *player;
            static Store shared;
            return shared;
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

        template<typename T, size_t N>
        bool setChoice(T State::*field, T value, T fallback, const std::pair<T, std::string_view> (&choices)[N]) {
            if (value != fallback && std::none_of(std::begin(choices), std::end(choices), [value](const auto &choice) { return choice.first == value; })) return false;
            return set(field, value);
        }
    } // namespace

    void selectUser(uint32_t persistentId) {
        player.reset();
        if (persistentId && persistentId != UINT32_MAX) player.emplace(persistentId);
    }

    void useRecoveryDefaults() {
        player.emplace(Store::Recovery{});
    }

    bool canPersonalize() { return player && player->writable; }
    bool usesSharedStore() { return !store().profile && store().writable; }
    bool usingPrevious() { return store().fallback; }
    bool personal() { return canPersonalize() && player->active; }

    bool setPersonal(bool enabled) {
        if (!canPersonalize()) return false;
        if (personal() == enabled) return true;
        State next = player->state;
        if (player->original.empty()) {
            // Inherit the display and privacy settings, never another user's lists.
            next = get();
            next.favorites.clear();
            next.recent.clear();
            next.pinnedSearch.clear();
        }
        return player->save(std::move(next), enabled);
    }

    const State &get() {
        return store().state;
    }

    bool setHints(Hints value) {
        return (value == Hints::Auto || value == Hints::Always || value == Hints::Off) && set(&State::hints, value);
    }

    bool setLayout(Layout value) {
        return (value == Layout::Classic || value == Layout::Rows || value == Layout::Covers) && set(&State::layout, value);
    }

    bool setPlaza(Plaza value) {
        return setChoice(&State::plaza, value, Plaza::Off, PLAZA_MODES);
    }

    bool setResidents(Residents value) {
        return setChoice(&State::residents, value, Residents::Visitors, CASTS);
    }

    bool setWorld(World value) {
        return setChoice(&State::world, value, World::Automatic, WORLDS);
    }

    bool setFirstRow(FirstRow value) {
        return (value == FirstRow::Favorites || (value == FirstRow::Recent && get().history) || value == FirstRow::Library) && set(&State::firstRow, value);
    }

    bool setPinnedSearch(const std::string &query) {
        return (query.empty() || validPin(query)) && set(&State::pinnedSearch, query);
    }

    bool setMusic(bool enabled) { return set(&State::music, enabled); }
    bool setEffects(bool enabled) { return set(&State::effects, enabled); }
    bool setMotion(bool enabled) { return set(&State::motion, enabled); }
    bool setUltraFast(bool enabled) { return set(&State::ultraFast, enabled); }

    bool setHistory(bool enabled) {
        if (get().history == enabled) {
            return true;
        }
        auto next    = get();
        next.history = enabled;
        if (!enabled) {
            next.recent.clear();
            if (next.firstRow == FirstRow::Recent) next.firstRow = FirstRow::Favorites;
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
