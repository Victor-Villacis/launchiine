#pragma once
#include "GamePicker.h"
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace SearchUi {
    enum class Action { None,
                        Edit,
                        Refine,
                        Clear };
    enum class Order { Best,
                       Alphabetical,
                       Favorites,
                       Recent };
    constexpr int Y = -298;

    // Same 1048 x 68 strip as tools/themes/search.mjs, centered in layout space.
    constexpr Action hit(int x, int y) {
        if (y < Y - 34 || y >= Y + 34) return Action::None;
        if (x >= -524 && x < 88) return Action::Edit;
        if (x >= 102 && x < 318) return Action::Refine;
        if (x >= 332 && x < 524) return Action::Clear;
        return Action::None;
    }

    // Keep the first ranked hit as names arrive on a cold start. Once the
    // player interacts, anchor both grids to the player's choice by title ID.
    struct Focus {
        bool followFirst = false;
        uint64_t select(const GamePicker::Layout &layout, uint64_t previous, uint64_t fallback) const {
            return followFirst ? layout.choose(0) : layout.choose(previous, fallback);
        }
    };

    inline std::string label(std::string_view raw) {
        const auto first = raw.find_first_not_of(" \t\r\n");
        if (first == raw.npos) return {};
        std::string out(raw.substr(first, raw.find_last_not_of(" \t\r\n") - first + 1));
        for (auto &c : out) {
            if (c == '\t' || c == '\r' || c == '\n') c = ' ';
        }
        return out;
    }

    struct Scope {
        const char *tag;
        const char *name;
    };
    inline constexpr Scope scopes[] = {
            {"@wiiu", "Wii U"},
            {"@wii", "Wii mode"},
            {"@vc", "Virtual Console"},
            {"@homebrew", "Homebrew"},
            {"@nes", "NES"},
            {"@snes", "Super NES"},
            {"@n64", "Nintendo 64"},
            {"@nds", "Nintendo DS"},
            {"@gba", "Game Boy Advance"},
            {"@tg16", "TurboGrafx-16"},
            {"@usb", "USB games"},
            {"@console", "Internal storage"},
            {"@system", "System apps"}};

    inline std::string_view terms(std::string_view original) {
        auto first = original.find_first_not_of(" \t\r\n");
        if (first == original.npos) return {};
        if (original[first] == '@') {
            first = original.find_first_not_of(" \t\r\n", original.find_first_of(" \t\r\n", first));
            if (first == original.npos) return {};
        }
        return original.substr(first);
    }

    inline std::string scoped(std::string_view query, std::string scope) {
        auto tail = terms(query);
        if (!scope.empty() && !tail.empty()) scope += ' ';
        scope += tail;
        return scope;
    }

    inline std::string display(const std::string &query) {
        const auto first = query.find_first_not_of(" \t\r\n");
        if (first == query.npos || query[first] != '@') return query;
        const auto token = GamePicker::normalizeForSearch(query.substr(first, query.find_first_of(" \t\r\n", first) - first));
        for (auto s : scopes) {
            if (token != GamePicker::normalizeForSearch(s.tag)) continue;
            const auto tail = terms(query);
            return tail.empty() ? s.name : std::string(s.name) + "  ·  " + std::string(tail);
        }
        return query;
    }

    constexpr const char *name(Order order) {
        switch (order) {
            case Order::Alphabetical:
                return "Name A-Z";
            case Order::Favorites:
                return "Favorites first";
            case Order::Recent:
                return "Recent first";
            default:
                return "Best match";
        }
    }

    // Reorder just the filtered view. Within each group preserve relevance
    // and the library's original tie order. Missing USB entries are ignored.
    inline void promote(std::vector<uint64_t> &ids, const std::vector<uint64_t> &saved) {
        auto first = ids.begin();
        for (auto id : saved) {
            auto it = std::find(first, ids.end(), id);
            if (it == ids.end()) continue;
            std::rotate(first, it, it + 1);
            ++first;
        }
    }
} // namespace SearchUi
