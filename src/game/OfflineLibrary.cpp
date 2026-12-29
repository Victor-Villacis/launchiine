#include "OfflineLibrary.h"
#include "PackageCheck.h"
#include "TitleId.h"
#include "gui/GamePicker.h"
#include <algorithm>
#include <array>
#include <map>
#include <numeric>
#include <utility>
#include <zlib.h>

namespace OfflineLibrary {
    namespace {
        using View                 = std::string_view;
        constexpr size_t MAX_ROW   = 8192;
        constexpr uint32_t MISSING = UINT32_MAX;

        template<size_t N>
        bool split(View row, std::array<View, N> &parts) {
            for (size_t i = 0; i < N - 1; ++i) {
                const auto sep = row.find('\t');
                if (sep == row.npos) return false;
                parts[i] = row.substr(0, sep);
                row.remove_prefix(sep + 1);
            }
            parts.back() = row;
            return row.find('\t') == row.npos;
        }

        // The parser retains views into untrusted, removable-media data.
        // Reject control bytes, overlong UTF-8, surrogates and truncated tails.
        bool validText(View text) {
            for (size_t i = 0; i < text.size();) {
                const uint8_t c = text[i++];
                if (c < 0x80) {
                    if ((c < 32 && c != '\t') || c == 0x7f) return false;
                    continue;
                }
                if (c < 0xc2 || c > 0xf4) return false;
                unsigned remaining = c < 0xe0 ? 1 : c < 0xf0 ? 2
                                                             : 3;
                if (remaining > text.size() - i) return false;
                const uint8_t first = text[i];
                if ((c == 0xe0 && first < 0xa0) || (c == 0xed && first >= 0xa0) ||
                    (c == 0xf0 && first < 0x90) || (c == 0xf4 && first >= 0x90)) return false;
                while (remaining--) {
                    if ((text[i++] & 0xc0) != 0x80) return false;
                }
            }
            return true;
        }

        bool number(View text, unsigned &out, unsigned limit) {
            out = 0;
            if (text.size() > 5) return false;
            for (char c : text) {
                if (c < '0' || c > '9') return false;
                out = 10 * out + (c - '0');
            }
            return out <= limit;
        }

        bool hex(View text, size_t length, uint64_t &out) {
            if (text.size() != length) return false;
            out = 0;
            for (char c : text) {
                if (c >= '0' && c <= '9') out = out * 16 + (c - '0');
                else if (c >= 'A' && c <= 'F')
                    out = out * 16 + (c - 'A' + 10);
                else
                    return false;
            }
            return true;
        }

        char lower(char c) {
            return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
        }

        bool equal(View a, View b) {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return lower(x) == lower(y); });
        }

        bool contains(View text, View word) {
            return std::search(text.begin(), text.end(), word.begin(), word.end(), [](char a, char b) { return lower(a) == lower(b); }) != text.end();
        }

        View product(View raw) {
            if (raw.size() >= 10 && raw.substr(0, 4) == "WUP-" && raw[5] == '-') return raw.substr(6, 4);
            return raw.size() == 4 || raw.size() == 6 ? raw : View{};
        }

        // Four alphanumeric characters. Distinct editions with the same
        // prefix must never collapse into one owned item.
        uint32_t productKey(View key) {
            if (key.size() < 4) return 0;
            uint32_t code = 0;
            for (char digit : key.substr(0, 4)) {
                const char c = lower(digit);
                if ((c < '0' || c > '9') && (c < 'a' || c > 'z')) return 0;
                code = code * 256 + static_cast<unsigned char>(c);
            }
            return code;
        }

        template<typename F>
        bool anyGenre(View fields, F test) {
            while (!fields.empty()) {
                const auto end = fields.find(',');
                auto value     = fields.substr(0, end);
                while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
                while (!value.empty() && value.back() == ' ') value.remove_suffix(1);
                if (!value.empty() && test(value)) return true;
                if (end == fields.npos) break;
                fields.remove_prefix(end + 1);
            }
            return false;
        }

        // Fold the extended spellings used in localized titles before the
        // shared picker handles ASCII, Latin-1 and combining accents. Work
        // only on the query and live names, never on each catalog row.
        std::string prepareName(View text) {
            constexpr View symbols = "\u00a0¡©®°´·¿™℃∞★☆♪、。「」〜・！＆（）＊＋，－：？～･";
            constexpr View vowels  = "ĀāĒēĪīǏǐŌōŪū";
            constexpr View ascii   = "aaeeiiiioouu";
            std::string out;
            out.reserve(text.size());
            for (size_t i = 0; i < text.size();) {
                const auto first = uint8_t(text[i]);
                if (first < 0xc2 || first >= 0xf0) {
                    out += text[i++];
                    continue;
                }
                const auto token = text.substr(i, first < 0xe0 ? 2 : 3);
                i += token.size();
                const auto vowel = vowels.find(token);
                if (token.size() == 2 && vowel != View::npos)
                    out += ascii[vowel / 2];
                else if ((first == 0xe2 && token.size() == 3 && uint8_t(token[1]) == 0x80) || symbols.find(token) != View::npos)
                    out += ' ';
                else
                    out += token;
            }
            return out;
        }

        std::string fold(const std::string &text) {
            auto name = GamePicker::normalizeForSearch(prepareName(text));
            if (name.size() <= 2) return {};
            name.pop_back();
            name.erase(0, 1);
            return name;
        }

        // A missing letter rules out a match before checking long localized
        // aliases. Ignore other characters so collisions cost work, not hits.
        uint32_t letters(View text) {
            uint32_t bits = 0;
            for (auto c : text) {
                c = lower(c);
                if (c >= 'a' && c <= 'z') bits |= 1u << (c - 'a');
            }
            return bits;
        }

        struct Label {
            View original;
            View names; // Pre-normalized primary name and aliases separated by pipes.
            View live;
            uint32_t mask = 0;
        };

        bool hasName(View names, View name) {
            if (name.empty()) return false;
            while (!names.empty()) {
                const auto end = names.find('|');
                if (names.substr(0, end) == name) return true;
                if (end == names.npos) break;
                names.remove_prefix(end + 1);
            }
            return false;
        }

        bool scoped(View tag, const Entry &entry) {
            if (tag.empty()) return true;
            if (tag == " usb ") return equal(entry.storage, "USB");
            if (tag == " internal ") return equal(entry.storage, "Console");
            if (tag == " homebrew ") return isHomebrewTitle(entry.liveId) || equal(entry.kind, "Homebrew");
            if (tag == " system ") return isSystemTitleId(entry.liveId);
            if (tag == " vc ") return entry.kind.substr(0, 3) == "VC-" || entry.platform == "Virtual Console" || entry.platform == "NES" || entry.platform == "Super NES" ||
                                      entry.platform == "Nintendo 64" || entry.platform == "Nintendo DS" || entry.platform == "Game Boy Advance" ||
                                      entry.platform == "TurboGrafx-16";
            constexpr std::pair<View, View> platforms[] = {{" wiiu ", "Wii U"}, {" wii ", "Wii"}, {" nes ", "NES"}, {" snes ", "Super NES"}, {" n64 ", "Nintendo 64"}, {" nds ", "Nintendo DS"}, {" gba ", "Game Boy Advance"}, {" tg16 ", "TurboGrafx-16"}, {" gamecube ", "GameCube"}};
            for (const auto &option : platforms) {
                if (tag == option.first) return entry.platform == option.second;
            }
            return false;
        }

        // One substitution, insertion, deletion or adjacent transposition.
        // Avoid a dynamic programming matrix per token. Never fuzzy-match IDs.
        bool oneEdit(View a, View b) {
            if (a.size() > b.size()) std::swap(a, b);
            if (b.size() - a.size() > 1) return false;
            size_t i = 0;
            while (i < a.size() && a[i] == b[i]) ++i;
            if (i == a.size()) return true;
            if (a.size() < b.size()) return a.substr(i) == b.substr(i + 1);
            if (a.substr(i + 1) == b.substr(i + 1)) return true;
            return i + 1 < a.size() && a[i] == b[i + 1] && a[i + 1] == b[i] && a.substr(i + 2) == b.substr(i + 2);
        }

        bool canCorrect(View word) {
            return word.size() >= 4 && word.size() <= 32 && word.find_first_not_of("abcdefghijklmnopqrstuvwxyz") == word.npos;
        }

        bool similar(View names, View word) {
            while (!names.empty()) {
                const auto end = names.find_first_of(" |");
                if (oneEdit(names.substr(0, end), word)) return true;
                if (end == names.npos) break;
                names.remove_prefix(end + 1);
            }
            return false;
        }

        bool initials(View names, View key) {
            for (size_t i = 0; i < names.size(); ++i) {
                if ((i && names[i - 1] != ' ' && names[i - 1] != '|') || names[i] != key.front()) continue;
                size_t pos = i, j = 1;
                for (; j < key.size(); ++j) {
                    const auto end = names.find_first_of(" |", pos);
                    if (end == names.npos || names[end] != ' ' || end + 1 == names.size() || names[end + 1] != key[j]) break;
                    pos = end + 1;
                }
                if (j == key.size()) return true;
            }
            return false;
        }

        enum Rank { Identity,
                    Exact,
                    Prefix,
                    Word,
                    Part,
                    Initials,
                    Publisher,
                    Count };

        Rank phraseRank(View text, View phrase) {
            if (text.empty()) return Count;
            Rank best = Count;
            for (auto pos = text.find(phrase); pos != text.npos; pos = text.find(phrase, pos + 1)) {
                if (!pos || text[pos - 1] == '|') {
                    const auto end = pos + phrase.size();
                    if (end == text.size() || text[end] == '|') return Exact;
                    best = Prefix;
                } else {
                    best = std::min(best, text[pos - 1] == ' ' ? Word : Part);
                }
                // A word or prefix can only be improved at another alias.
                if (best <= Word) {
                    pos = text.find('|', pos);
                    if (pos == text.npos) break;
                }
            }
            return best;
        }

        struct Matcher {
            GamePicker::Query query;
            std::string phrase;
            View literal;
            uint32_t mask = 0;

            explicit Matcher(const std::string &text) : query(prepareName(text)) {
                // A localized spelling can contain characters outside the
                // picker’s Latin fold, such as ß, æ, or Roman numerals. Keep
                // exact UTF-8 matches available even when folding differs.
                if (std::any_of(text.begin(), text.end(), [](unsigned char c) { return c >= 0x80; })) literal = text;
                for (const auto &word : query.words) {
                    if (!phrase.empty()) phrase += ' ';
                    phrase += word;
                }
                if (!query.titleId) mask = letters(phrase);
            }

            Rank rank(const Entry &entry, const Label &label) const {
                if (!literal.empty() && (literal == label.original || hasName(entry.aliases, literal))) return Exact;
                if (mask & ~label.mask) return Count;
                if (query.titleId) return query.titleId == entry.titleId || query.titleId == entry.liveId ? Identity : Count;
                if ((phrase.size() == 4 || phrase.size() == 6) && equal(entry.product.substr(0, phrase.size()), phrase)) return Identity;
                auto best = std::min(phraseRank(label.names, phrase), phraseRank(label.live, phrase));
                if (best != Count) return best;
                if (query.acceptsInitials() && (initials(label.names, phrase) || initials(label.live, phrase))) return Initials;
                if (query.words.size() > 1) {
                    auto combined = Word;
                    for (const auto &word : query.words) {
                        combined = std::max(combined, std::min(phraseRank(label.names, word), phraseRank(label.live, word)));
                        if (combined == Count) break;
                    }
                    if (combined != Count) return combined;
                }
                if (phrase.size() >= 3 && contains(entry.publisher, phrase)) return Publisher;
                return Count;
            }

            bool corrected(const Label &label) const {
                const auto missing = mask & ~label.mask;
                if (missing & (missing - 1)) return false;
                bool changed = false;
                for (const auto &word : query.words) {
                    if (label.names.find(word) != View::npos || label.live.find(word) != View::npos) continue;
                    if (changed || !canCorrect(word) || (!similar(label.names, word) && !similar(label.live, word))) return false;
                    changed = true;
                }
                return changed;
            }
        };
    } // namespace

    struct Index::Data {
        std::string bytes;
        std::vector<Entry> rows;
        std::vector<Label> labels;
        std::vector<uint32_t> packages, installed;
        std::vector<Live> live;
        struct Names {
            std::string key, folded;
        };
        std::vector<Names> names;
        std::array<std::vector<std::string>, 4> filters;
        size_t catalogSize = 0;
        std::vector<std::string> platforms;

        bool append(View line) {
            std::array<View, 14> fields;
            if (line.size() >= MAX_ROW || !validText(line) || !split(line, fields)) return false;
            Entry e{fields[0], fields[2], fields[3], fields[4], fields[5], fields[8], fields[9], fields[10], fields[11], fields[12], 0, 0, 0, 0, {}, false};
            if (e.key.size() < 3 || e.key.size() > 48 || e.key[1] != ':' ||
                e.key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:._-") != View::npos ||
                e.title.empty() || !number(fields[6], e.year, 9999) || !number(fields[7], e.players, 999)) return false;
            if (!fields[1].empty() && (!hex(fields[1], 16, e.titleId) || !e.titleId)) return false;
            if (!e.product.empty() && ((e.product.size() != 4 && e.product.size() != 6) ||
                                       e.product.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != View::npos)) return false;
            if (e.key.front() == 'T') {
                if (!e.titleId || e.key.substr(2) != fields[1]) return false;
            } else if ((e.key.front() != 'U' && e.key.front() != 'W') || e.key.substr(2) != e.product)
                return false;
            if (!e.folder.empty()) {
                if (!e.titleId || !PackageCheck::validFolder(e.folder)) return false;
                packages.push_back(rows.size());
            }
            rows.push_back(e);
            labels.push_back({e.title, fields[13], {}, letters(fields[13]) | letters(e.product) | letters(e.publisher)});
            return true;
        }

        bool read() {
            View body(bytes);
            const auto end = body.find('\n');
            std::array<View, 4> header;
            unsigned count, packageCount;
            uint64_t checksum;
            if (end > 40 || !split(body.substr(0, end), header) || header[0] != "LUI1" || header[1].empty() || header[2].empty() ||
                !number(header[1], count, MAX_ENTRIES) || !count || !number(header[2], packageCount, count) || !hex(header[3], 8, checksum)) return false;
            body.remove_prefix(end + 1);
            if (crc32(0, reinterpret_cast<const Bytef *>(body.data()), body.size()) != checksum) return false;
            rows.reserve(count + 512);
            labels.reserve(count + 512);
            std::vector<uint64_t> ids;
            std::vector<View> keys;
            keys.reserve(count);
            while (!body.empty()) {
                const auto length = body.find('\n');
                if (length == body.npos || rows.size() == count || !append(body.substr(0, length))) return false;
                keys.push_back(rows.back().key);
                if (rows.back().titleId) ids.push_back(rows.back().titleId);
                body.remove_prefix(length + 1);
            }
            if (rows.size() != count || packages.size() != packageCount) return false;
            std::sort(keys.begin(), keys.end());
            std::sort(ids.begin(), ids.end());
            if (std::adjacent_find(keys.begin(), keys.end()) != keys.end() ||
                std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return false;
            catalogSize = rows.size();
            if (!buildFilters()) return false;
            platforms = filters[static_cast<size_t>(Facet::Platform)];
            return true;
        }

        bool buildFilters() {
            std::array<std::set<View>, 4> groups;
            auto add = [&](Facet facet, View text) {
                if (!text.empty()) groups[static_cast<size_t>(facet)].insert(text);
            };
            std::set<unsigned> years;
            for (const auto &e : rows) {
                add(Facet::Platform, e.platform);
                add(Facet::Publisher, e.publisher);
                if (e.year) years.insert(e.year);
                if (anyGenre(e.genre, [&](View genre) {
                        add(Facet::Genre, genre);
                        return groups[static_cast<size_t>(Facet::Genre)].size() > MAX_ENTRIES;
                    })) return false;
            }
            for (size_t i = 0; i < groups.size(); ++i) {
                filters[i].clear();
                filters[i].reserve(groups[i].size());
                for (auto value : groups[i]) filters[i].emplace_back(value);
            }
            for (auto it = years.rbegin(); it != years.rend(); ++it) filters[static_cast<size_t>(Facet::Year)].push_back(std::to_string(*it));
            return true;
        }
    };

    Index::Index() : data(std::make_unique<Data>()) {}
    Index::~Index() = default;

    bool Index::parse(std::string bytes) {
        if (bytes.size() > MAX_BYTES) return false;
        auto next   = std::make_unique<Data>();
        next->bytes = std::move(bytes);
        if (!next->read()) return false;
        data  = std::move(next);
        fuzzy = false;
        return true;
    }

    const std::vector<Live> &Index::boundTitles() const { return data->live; }
    size_t Index::size() const { return data->rows.size(); }
    size_t Index::installers() const { return data->packages.size(); }
    const Entry &Index::at(size_t i) const { return data->rows.at(i); }
    const std::vector<std::string> &Index::facets(Facet f) const { return data->filters.at(static_cast<size_t>(f)); }

    void Index::bind(std::vector<Live> titles) {
        auto &d = *data;
        fuzzy   = false;
        // Detach all previous live views before replacing their storage.
        d.rows.resize(d.catalogSize);
        d.labels.resize(d.catalogSize);
        for (auto i : d.installed) {
            if (i >= d.catalogSize) continue;
            auto &e          = d.rows[i];
            e.title          = d.labels[i].original;
            d.labels[i].live = {};
            d.labels[i].mask = letters(d.labels[i].names) | letters(e.product) | letters(e.publisher);
            e.liveId         = 0;
            e.storage        = {};
            e.favorite       = false;
        }
        d.installed.clear();
        d.live = std::move(titles);
        d.names.clear();
        d.names.resize(d.live.size());

        // O(live) lookup space. Installed IDs always win over possible product
        // matches. A duplicate code on either side disables code matching.
        std::map<uint64_t, uint32_t> byId;
        std::map<uint32_t, uint32_t> byProduct;
        std::vector<uint32_t> matches(d.live.size(), MISSING);
        for (uint32_t i = 0; i < d.live.size(); ++i) {
            const auto &item = d.live[i];
            if (!item.id || item.id >> 32 == 0x0005000e || item.id >> 32 == 0x0005000c || !byId.emplace(item.id, i).second) continue;
            auto &name  = d.names[i];
            name.folded = fold(item.title);
            if (!item.shortName.empty() && item.shortName != item.title) name.folded += "|" + fold(item.shortName);
            if (item.id >> 32 != 0x00050000) continue;
            const auto code = productKey(product(item.product));
            if (code && !byProduct.emplace(code, i).second) byProduct[code] = MISSING;
        }
        std::map<uint32_t, uint32_t> candidates;
        for (uint32_t i = 0; i < d.catalogSize; ++i) {
            const auto &e = d.rows[i];
            if (e.key.front() == 'W' || e.kind == "Update") continue;
            if (e.titleId) {
                const auto found = byId.find(e.titleId);
                if (found != byId.end()) matches[found->second] = i;
            }
            if (e.key.front() != 'U') continue;
            const auto code = productKey(e.product);
            if (code && byProduct.count(code) && !candidates.emplace(code, i).second) candidates[code] = MISSING;
        }
        for (const auto &candidate : candidates) {
            const auto live = byProduct.at(candidate.first);
            const auto row  = candidate.second;
            if (live == MISSING || row == MISSING || matches[live] != MISSING || d.rows[row].titleId) continue;
            // A donor product code alone does not identify an injected game.
            const View names = d.names[live].folded;
            if (hasName(d.labels[row].names, names.substr(0, names.find('|')))) matches[live] = row;
        }

        auto &platforms = d.filters[static_cast<size_t>(Facet::Platform)];
        platforms       = d.platforms;
        for (const auto &item : byId) {
            const auto &source = d.live[item.second];
            auto &cached       = d.names[item.second];
            auto index         = matches[item.second];
            if (index == MISSING) {
                index      = d.rows.size();
                cached.key = "T:" + titleIdText(source.id);
                Entry e;
                e.key      = cached.key;
                e.titleId  = source.id;
                e.product  = product(source.product);
                e.platform = source.platform;
                if (!source.platform.empty() && std::find(platforms.begin(), platforms.end(), source.platform) == platforms.end()) {
                    platforms.push_back(source.platform);
                }
                e.kind = isHomebrewTitle(source.id) ? "Homebrew" : isSystemTitleId(source.id) ? "System"
                                                                                              : "Game";
                d.rows.push_back(e);
                d.labels.push_back({});
            }
            auto &e = d.rows[index];
            if (!source.title.empty()) e.title = source.title;
            if (e.title.empty()) e.title = e.key;
            e.liveId             = source.id;
            e.storage            = source.storage;
            e.favorite           = source.favorite;
            d.labels[index].live = cached.folded;
            d.labels[index].mask |= letters(cached.folded) | letters(e.product);
            d.installed.push_back(index);
        }
        std::sort(d.installed.begin(), d.installed.end(), [&](uint32_t a, uint32_t b) {
            return d.labels[a].live == d.labels[b].live ? d.rows[a].liveId < d.rows[b].liveId : d.labels[a].live < d.labels[b].live;
        });
        std::sort(platforms.begin(), platforms.end());
    }

    std::vector<uint32_t> Index::search(const Query &query, const std::set<std::string> &wishlist) const {
        fuzzy              = false;
        const auto &d      = *data;
        const auto *subset = query.scope == Scope::Mine ? &d.installed : query.scope == Scope::Installers ? &d.packages
                                                                                                          : nullptr;
        const auto count   = subset ? subset->size() : d.rows.size();
        if (!count || (query.wishlistOnly && wishlist.empty()) || query.text.size() > 256) return {};
        // Opening a scope without filters already has a complete, ordered
        // result. Avoid touching every catalog row just to accept it.
        Matcher matcher(query.text);
        const bool unfiltered = !query.year && !query.players && query.platform.empty() && query.publisher.empty() &&
                                query.genre.empty() && !query.wishlistOnly && matcher.query.tag.empty();
        if (unfiltered && matcher.phrase.empty()) {
            if (subset) return *subset;
            std::vector<uint32_t> all(count);
            std::iota(all.begin(), all.end(), 0u);
            return all;
        }
        const auto filter = [&](const Entry &e) {
            if (unfiltered) return true;
            return (!query.year || e.year == query.year) && e.players >= query.players &&
                   (query.platform.empty() || equal(e.platform, query.platform)) &&
                   (query.publisher.empty() || equal(e.publisher, query.publisher)) &&
                   (query.genre.empty() || anyGenre(e.genre, [&](View value) { return equal(value, query.genre); })) &&
                   scoped(matcher.query.tag, e) && (!query.wishlistOnly || wishlist.count(std::string(e.key)));
        };
        std::vector<uint32_t> result;
        result.reserve(count);
        std::array<std::vector<uint32_t>, Count> ranks;
        for (uint32_t i = 0; i < count; ++i) {
            const auto index = subset ? (*subset)[i] : i;
            const auto &e    = d.rows[index];
            if (!filter(e)) continue;
            if (matcher.phrase.empty()) result.push_back(index);
            else {
                const auto rank = matcher.rank(e, d.labels[index]);
                if (rank != Count) ranks[rank].push_back(index);
            }
        }
        for (const auto &group : ranks) result.insert(result.end(), group.begin(), group.end());
        if (!result.empty() || matcher.query.titleId || std::none_of(matcher.query.words.begin(), matcher.query.words.end(), canCorrect)) return result;
        // Avoid spelling work on normal matches. Only one misspelled token
        // may be corrected in the entire query.
        for (uint32_t i = 0; i < count; ++i) {
            const auto index = subset ? (*subset)[i] : i;
            if (filter(d.rows[index]) && matcher.corrected(d.labels[index])) result.push_back(index);
        }
        fuzzy = !result.empty();
        return result;
    }
} // namespace OfflineLibrary
