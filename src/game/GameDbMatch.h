#pragma once

#include "GameDb.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

// GameTDB has two catalogs. An installed product code can identify the base of
// an inject, so keep the catalog ID separate from the key used by the menu.
namespace GameDbMatch {
    inline bool appendCharacter(const std::string &entity, std::string &out) {
        bool hex    = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
        size_t i    = hex ? 2 : 1;
        uint32_t cp = 0;
        for (; i < entity.size(); ++i) {
            unsigned char c = (unsigned char) entity[i];
            if (c >= '0' && c <= '9') {
                cp = cp * (hex ? 16 : 10) + (c - '0');
            } else if (hex && tolower(c) >= 'a' && tolower(c) <= 'f') {
                cp = cp * 16 + (tolower(c) - 'a' + 10);
            } else {
                return false;
            }
            if (cp > 0x10FFFF) {
                return false;
            }
        }
        if ((cp < 32 && cp != 9 && cp != 10 && cp != 13) || (cp >= 0xD800 && cp <= 0xDFFF) || cp == 0xFFFE || cp == 0xFFFF) {
            return false;
        }
        if (cp < 0x80) {
            out += (char) cp;
        } else if (cp < 0x800) {
            out += (char) (0xC0 | (cp >> 6));
            out += (char) (0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += (char) (0xE0 | (cp >> 12));
            out += (char) (0x80 | ((cp >> 6) & 0x3F));
            out += (char) (0x80 | (cp & 0x3F));
        } else {
            out += (char) (0xF0 | (cp >> 18));
            out += (char) (0x80 | ((cp >> 12) & 0x3F));
            out += (char) (0x80 | ((cp >> 6) & 0x3F));
            out += (char) (0x80 | (cp & 0x3F));
        }
        return true;
    }

    inline std::string decodeEntities(const std::string &in) {
        std::string out;
        out.reserve(in.size());
        for (size_t i = 0; i < in.size(); i++) {
            if (in[i] != '&') {
                out += in[i];
                continue;
            }
            size_t end = i + 1;
            while (end < in.size() && end - i <= 10 && in[end] != ';' && in[end] != '&') {
                ++end;
            }
            if (end == in.size() || in[end] != ';') {
                out += in[i];
                continue;
            }
            std::string e = in.substr(i + 1, end - i - 1);
            if (e == "amp") {
                out += '&';
            } else if (e == "lt") {
                out += '<';
            } else if (e == "gt") {
                out += '>';
            } else if (e == "quot") {
                out += '"';
            } else if (e == "apos") {
                out += '\'';
            } else if (e.empty() || e[0] != '#' || !appendCharacter(e, out)) {
                out.append(in, i, end - i + 1);
            }
            i = end;
        }
        return out;
    }

    // Keep lookups inside the current game and locale. Missing optional tags
    // must never trigger a search through the rest of the database.
    inline std::string tagText(const std::string &game, const char *tag, size_t from = 0, size_t to = std::string::npos) {
        std::string open = std::string("<") + tag + ">";
        size_t start     = game.find(open, from);
        if (start == std::string::npos || start >= to) {
            return "";
        }
        start += open.size();
        size_t end = game.find(std::string("</") + tag + ">", start);
        if (end == std::string::npos || end > to) {
            return "";
        }
        return decodeEntities(game.substr(start, end - start));
    }

    inline std::string tagAttribute(const std::string &game, const char *tag, const char *attr) {
        size_t start = game.find(std::string("<") + tag + " ");
        if (start == std::string::npos) {
            return "";
        }
        size_t close    = game.find('>', start);
        std::string key = std::string(" ") + attr + "=\"";
        size_t a        = game.find(key, start);
        if (close == std::string::npos || a == std::string::npos || a > close) {
            return "";
        }
        a += key.size();
        size_t b = game.find('"', a);
        return b >= close ? "" : decodeEntities(game.substr(a, b - a));
    }

    inline std::string localizedText(const std::string &game, const std::string &localeTag, const char *tag) {
        size_t start = game.find(localeTag);
        if (start == std::string::npos) {
            return "";
        }
        size_t end = game.find("</locale>", start);
        if (end == std::string::npos || game.find("<locale ", start + 1) < end) {
            return "";
        }
        return tagText(game, tag, start, end);
    }

    inline GameDb::Info readGame(const std::string &game, const std::string &localeTag) {
        GameDb::Info info;
        info.title     = localizedText(game, localeTag, "title");
        info.synopsis  = localizedText(game, localeTag, "synopsis");
        info.developer = tagText(game, "developer");
        info.publisher = tagText(game, "publisher");
        info.year      = tagAttribute(game, "date", "year");
        info.genre     = tagText(game, "genre");
        info.players   = tagAttribute(game, "input", "players");
        return info;
    }

    inline void applyTranslation(GameDb::Info &target, const GameDb::Info &local) {
        // Only translate the matched release. On a shared base the same menu
        // key can point to a completely different game in the local catalog.
        if (target.tdbId.empty() || target.tdbId != local.tdbId) {
            return;
        }
        for (auto field : {&GameDb::Info::title, &GameDb::Info::synopsis, &GameDb::Info::developer, &GameDb::Info::publisher,
                           &GameDb::Info::year, &GameDb::Info::genre, &GameDb::Info::players}) {
            if (!(local.*field).empty()) {
                target.*field = local.*field;
            }
        }
    }

    inline bool validId(const std::string &id) {
        return (id.size() == 4 || id.size() == 6) && std::all_of(id.begin(), id.end(), [](unsigned char c) { return isalnum(c); });
    }

    inline std::string normalizeName(const std::string &in) {
        std::string out;
        for (unsigned char c : in) {
            if (isalnum(c)) {
                out += (char) tolower(c);
            }
        }
        if (out.rfind("the", 0) == 0 && out.size() > 6 && in.size() > 3 && !isalnum((unsigned char) in[3])) {
            out = out.substr(3);
        }
        return out;
    }

    // Compare sorted tokens so a word can only count once per occurrence.
    // Canonicalize sequel numbers before comparing either IDs or fuzzy names.
    inline std::vector<std::string> matchWords(const std::string &name) {
        static const std::map<std::string, std::string> same = {{"zero", "0"}, {"one", "1"}, {"two", "2"}, {"three", "3"}, {"ii", "2"}, {"iii", "3"}, {"iv", "4"}, {"v", "5"}, {"vi", "6"}, {"vii", "7"}, {"viii", "8"}, {"ix", "9"}, {"x", "10"}};
        std::vector<std::string> words;
        std::string word;
        for (unsigned char c : name + " ") {
            if (isalnum(c)) {
                word += (char) tolower(c);
            } else if (!word.empty()) {
                if (word != "the" && word != "and" && word != "of" && word != "an") {
                    auto it = same.find(word);
                    if (it != same.end()) {
                        words.push_back(it->second);
                    } else if (word.size() >= 2 || isdigit((unsigned char) word[0])) {
                        words.push_back(word);
                    }
                }
                word.clear();
            }
        }
        std::sort(words.begin(), words.end());
        return words;
    }

    inline size_t commonWords(const std::vector<std::string> &a, const std::vector<std::string> &b) {
        size_t common = 0;
        size_t i = 0, j = 0;
        while (i < a.size() || j < b.size()) {
            if (i < a.size() && j < b.size() && a[i] == b[j]) {
                ++common;
                ++i;
                ++j;
                continue;
            }
            const std::string &extra = j == b.size() || (i < a.size() && a[i] < b[j]) ? a[i++] : b[j++];
            if (isdigit((unsigned char) extra[0])) {
                return 0; // wrong sequel, even when most of the title agrees
            }
        }
        return common;
    }

    inline bool namesFit(const std::string &ours, const std::string &theirs) {
        // A verified product code may have a shortened menu name, a translated
        // subtitle or a branding suffix. Keep fuzzy name-only matching stricter.
        auto comparable = [](const std::string &value) {
            std::string name = value;
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char) tolower(c); });
            const auto brand = name.find(" powered by ");
            if (brand != std::string::npos) {
                name.resize(brand);
            }
            const auto anniversary = name.find(" anniversary");
            if (anniversary != std::string::npos) {
                size_t pos = name.rfind(' ', anniversary - 1);
                if (pos != std::string::npos && isdigit((unsigned char) name[pos + 1])) {
                    name.resize(pos);
                }
            }
            auto words = matchWords(name);
            // A subtitle can spell out the same sequel number a second time.
            words.erase(std::unique(words.begin(), words.end()), words.end());
            return words;
        };
        auto a = comparable(ours), b = comparable(theirs);
        return a.empty() || b.empty() || commonWords(a, b) * 2 >= a.size();
    }

    inline float nameScore(const std::vector<std::string> &a, const std::vector<std::string> &b) {
        if (a.empty() || b.empty()) {
            return 0.0f;
        }
        size_t common = commonWords(a, b);
        float score   = (float) common / (float) std::max(a.size(), b.size());
        // A release may add a series prefix to an otherwise identical title.
        if (common == a.size() && a.size() >= 3) {
            score = std::max(score, 0.8f);
        }
        return score;
    }

    inline int regionRank(const std::string &tdbId) {
        char r = tdbId.size() >= 4 ? tdbId[3] : '?';
        return r == 'E' ? 3 : r == 'P' ? 2
                      : r == 'J'       ? 1
                                       : 0;
    }

    inline void parseDatabase(const std::string &xml, const std::set<std::string> &ids, const std::string &lang,
                              const std::map<std::string, std::string> &titles, std::map<std::string, GameDb::Info> &out) {
        std::multimap<std::string, std::string> shortIds, byName;
        for (const auto &id : ids) {
            if (validId(id)) {
                shortIds.emplace(id.substr(0, 4), id);
            }
            auto title = titles.find(id);
            if (lang == "EN" && title != titles.end()) {
                std::string normalized = normalizeName(title->second);
                if (normalized.size() >= 4) {
                    byName.emplace(normalized, id);
                }
            }
        }

        // Prefer the exact product code, then the four-character eShop code,
        // then a title match. Catalog order must not change the winner.
        constexpr int SHORT_CODE = 5; // region scores occupy 1..4
        constexpr int FULL_CODE  = 6;
        std::map<std::string, int> best;
        std::string localeTag = "<locale lang=\"" + lang + "\">";
        size_t pos            = 0;
        while ((pos = xml.find("<game ", pos)) != std::string::npos) {
            size_t end = xml.find("</game>", pos);
            if (end == std::string::npos) {
                break;
            }
            std::string game = xml.substr(pos, end - pos);
            pos              = end + 7;
            // If a record is truncated, avoid combining its ID with the
            // following game's name, description or release year.
            game.erase(0, game.rfind("<game "));
            std::string tdbId = tagText(game, "id");
            if (!validId(tdbId)) {
                continue;
            }
            std::string name = lang == "EN" ? localizedText(game, localeTag, "title") : "";
            auto consider    = [&](const std::string &key, int priority) {
                int &current = best[key];
                if (priority < current || (priority == current && tdbId >= out.at(key).tdbId)) {
                    return;
                }
                auto title = titles.find(key);
                if (lang == "EN" && priority >= SHORT_CODE && title != titles.end() && !namesFit(title->second, name)) {
                    return;
                }
                GameDb::Info info = readGame(game, localeTag);
                info.tdbId        = tdbId;
                out[key]          = std::move(info);
                current           = priority;
            };
            if (ids.count(tdbId)) {
                consider(tdbId, FULL_CODE);
            }
            if (tdbId.size() == 4) {
                auto range = shortIds.equal_range(tdbId);
                for (auto it = range.first; it != range.second; ++it) {
                    consider(it->second, SHORT_CODE);
                }
            }
            if (!name.empty()) {
                auto range = byName.equal_range(normalizeName(name));
                for (auto it = range.first; it != range.second; ++it) {
                    consider(it->second, 1 + regionRank(tdbId));
                }
            }
        }
    }
} // namespace GameDbMatch
