#pragma once

#include "UpdateBadges.h"
#include <algorithm>
#include <charconv>
#include <string_view>

// Tagaya data and the existing updates.txt cache. Build a complete list before
// replacing a previous one. A malformed response must not clear working badges.
namespace UpdateList {
    constexpr size_t MAX_BYTES        = 4 * 1024 * 1024;
    constexpr size_t MAX_UPDATES      = 32768;
    constexpr int64_t RECHECK_SECONDS = 6 * 60 * 60;

    struct Cache {
        int64_t checkedAt = 0;
        UpdateBadges::Versions latest;

        bool fresh(int64_t now) const {
            return !latest.empty() && checkedAt > 0 && now >= checkedAt && now - checkedAt < RECHECK_SECONDS;
        }
    };

    template<typename Integer>
    bool number(std::string_view text, Integer &out, int base = 10) {
        if (text.empty()) {
            return false;
        }
        const char *end = text.data() + text.size();
        auto result     = std::from_chars(text.data(), end, out, base);
        return result.ec == std::errc{} && result.ptr == end;
    }

    inline Cache parseCache(std::string_view text) {
        Cache cache;
        if (text.size() > MAX_BYTES) {
            return cache;
        }
        while (!text.empty()) {
            auto end  = text.find('\n');
            auto line = text.substr(0, end);
            text.remove_prefix(end == text.npos ? text.size() : end + 1);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            if (line.empty()) {
                continue;
            }
            if (line.substr(0, 8) == "checked ") {
                if (!number(line.substr(8), cache.checkedAt) || cache.checkedAt < 0) {
                    cache.checkedAt = 0;
                }
                continue;
            }
            uint32_t id;
            uint16_t version;
            if (line.size() <= 9 || line[8] != ' ' || !number(line.substr(0, 8), id, 16) || !number(line.substr(9), version)) {
                return {};
            }
            cache.latest[id] = version;
            if (cache.latest.size() > MAX_UPDATES) {
                return {};
            }
        }
        return cache;
    }

    inline std::string_view field(std::string_view record, std::string_view open, std::string_view close) {
        auto start = record.find(open);
        if (start == record.npos) {
            return {};
        }
        start += open.size();
        auto end = record.find(close, start);
        return end == record.npos ? std::string_view{} : record.substr(start, end - start);
    }

    inline UpdateBadges::Versions parse(std::string_view xml) {
        UpdateBadges::Versions latest;
        if (xml.size() > MAX_BYTES) {
            return {};
        }
        // Bound every lookup to this title. A missing version must never
        // inherit the next title's version.
        while (true) {
            auto start = xml.find("<title>");
            if (start == xml.npos) {
                break;
            }
            xml.remove_prefix(start + 7);
            auto end   = xml.find("</title>");
            auto title = xml.substr(0, end);
            if (end == xml.npos || title.find("<title>") != title.npos) {
                return {};
            }
            xml.remove_prefix(end + 8);
            uint64_t id;
            if (!number(field(title, "<id>", "</id>"), id, 16)) {
                return {};
            }
            if ((id >> 32) != UpdateBadges::UPDATE_UPPER) {
                continue;
            }
            uint16_t version;
            if (!number(field(title, "<version>", "</version>"), version)) {
                return {};
            }
            auto &newest = latest[static_cast<uint32_t>(id)];
            newest       = std::max(newest, version);
            if (latest.size() > MAX_UPDATES) {
                return {};
            }
        }
        // The version-list container must also have closed after the last row.
        auto close = xml.find("</");
        if (close == xml.npos || xml.find('>', close + 2) == xml.npos) {
            return {};
        }
        return latest;
    }
} // namespace UpdateList
