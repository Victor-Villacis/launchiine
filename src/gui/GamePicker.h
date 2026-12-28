#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Pure picker logic shared by all layouts. No controller, graphics or filesystem calls.
namespace GamePicker {
    constexpr int32_t COLS     = 5;
    constexpr int32_t ROWS     = 3;
    constexpr int32_t PER_PAGE = COLS * ROWS;

    //! Lower case, strip accents of Latin-1 letters (é -> e, ç -> c), and turn punctuation and
    //! whitespace into single spaces. "The Legend of Zelda: Breath" -> " the legend of zelda breath "
    inline std::string normalizeForSearch(const std::string &in) {
        static const char latin1Fold[64 + 1] =
                "aaaaaaaceeeeiiii"  // C0-CF
                "dnooooo*ouuuuyts"  // D0-DF
                "aaaaaaaceeeeiiii"  // E0-EF
                "dnooooo/ouuuuyty"; // F0-FF
        std::string out = " ";
        for (size_t i = 0; i < in.size(); i++) {
            auto c   = (unsigned char) in[i];
            char add = 0;
            if (c >= 'A' && c <= 'Z') {
                add = (char) (c - 'A' + 'a');
            } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                add = (char) c;
            } else if (c == 0xC3 && i + 1 < in.size()) {
                //! UTF-8 for U+00C0..U+00FF
                auto next = (unsigned char) in[i + 1];
                if (next >= 0x80 && next <= 0xBF) {
                    add = latin1Fold[next - 0x80];
                    if (add == '*' || add == '/') {
                        add = ' ';
                    }
                    i++;
                }
            } else if (c == 0xCC && i + 1 < in.size() && ((unsigned char) in[i + 1] & 0xC0) == 0x80) {
                ++i; // combining accents in decomposed names, e.g. "e" followed by U+0301
                continue;
            } else if (c >= 0x80) {
                //! other non ASCII (Japanese, symbols like ™): keep as is so it can still match
                out += (char) c;
                continue;
            }
            if (add == 0) {
                add = ' ';
            }
            if (add == ' ' && out.back() == ' ') {
                continue;
            }
            out += add;
        }
        if (out.back() != ' ') {
            out += ' ';
        }
        return out;
    }

    inline std::vector<std::string> splitWords(const std::string &normalized) {
        std::vector<std::string> words;
        std::string current;
        for (char c : normalized) {
            if (c == ' ') {
                if (!current.empty()) {
                    words.push_back(current);
                    current.clear();
                }
            } else {
                current += c;
            }
        }
        if (!current.empty()) {
            words.push_back(current);
        }
        return words;
    }

    // Lower values come first. Preserve the index order within each group.
    enum class Rank : uint8_t { Identity,
                                Exact,
                                Prefix,
                                Word,
                                Substring,
                                Initials,
                                Metadata,
                                None };

    //! Alongside words in names, accept an exact four-character product key ("AMKE")
    //! or full title ID ("00050000-1010EC00"). Short numbers still search names only.
    struct Query {
        std::string text;
        std::vector<std::string> words;
        uint64_t titleId = 0;
        std::string tag;

        explicit Query(const std::string &filter = "") : text(normalizeForSearch(filter)), words(splitWords(text)) {
            if (words.empty()) {
                text.clear();
                return;
            }
            const auto first = filter.find_first_not_of(" \t\n\r");
            if (first != std::string::npos && filter[first] == '@') {
                tag = words.front() == "console" ? " internal " : " " + words.front() + " ";
                words.erase(words.begin());
            }
            // Three or more consecutive initials are useful on a gamepad.
            // Never interpret a short number or a UTF-8 byte as an initial.
            if (words.size() == 1) {
                const auto &word = words.front();
                initials         = word.size() >= 3 && word.size() <= 8 &&
                           word.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == word.npos &&
                           word.find_first_not_of("0123456789") != word.npos;
            }
            std::string key;
            if (words.size() == 1 && words[0].size() == 16) {
                key = words[0];
            } else if (words.size() == 2 && words[0].size() == 8 && words[1].size() == 8) {
                key = words[0] + words[1];
            }
            for (char c : key) {
                if (c >= '0' && c <= '9') {
                    titleId = titleId * 16 + (c - '0');
                } else if (c >= 'a' && c <= 'f') {
                    titleId = titleId * 16 + (c - 'a' + 10);
                } else {
                    titleId = 0;
                    break;
                }
            }
        }

        bool acceptsInitials() const { return initials; }
        bool sameAs(const Query &other) const { return text == other.text && tag == other.tag; }

        // Both names are normalized once when metadata arrives. Keep them
        // separate so the same short and long name is still an exact hit.
        Rank rank(std::string_view name, uint64_t id, std::string_view productCode, std::string_view tags = {}, std::string_view alias = {}) const {
            if (!tag.empty() && tags.find(tag) == tags.npos) return Rank::None;
            if (words.empty()) return Rank::Metadata;
            if ((titleId && titleId == id) || productMatches(productCode)) return Rank::Identity;

            std::string_view phrase(text);
            if (!tag.empty()) phrase.remove_prefix(phrase.find(' ', 1));
            if (name == phrase || alias == phrase) return Rank::Exact;
            phrase.remove_suffix(1); // A partially typed last word is a prefix.
            if (name.substr(0, phrase.size()) == phrase || alias.substr(0, phrase.size()) == phrase) return Rank::Prefix;

            Rank best = Rank::Word;
            for (const auto &word : words) {
                auto match = wordRank(name, word);
                if (match != Rank::Word && !alias.empty() && alias != name) match = std::min(match, wordRank(alias, word));
                if (match == Rank::None) {
                    if (initials && (hasInitials(name, word) || (alias != name && hasInitials(alias, word)))) return Rank::Initials;
                    // Keep partial names and numbers out of the platform index.
                    // An explicit filter restricts the remaining words to names.
                    if (!tag.empty() || word.size() < 3 || word.find_first_not_of("0123456789") == word.npos ||
                        wordRank(tags, word, true) != Rank::Word) return Rank::None;
                    match = Rank::Metadata;
                }
                best = std::max(best, match);
            }
            return best;
        }

        bool matches(std::string_view name, uint64_t id, std::string_view productCode, std::string_view tags = {}, std::string_view alias = {}) const {
            return rank(name, id, productCode, tags, alias) != Rank::None;
        }

    private:
        bool initials = false;

        bool productMatches(std::string_view code) const {
            if (words.size() != 1 || words.front().size() != 4 || code.size() < 10 || code.substr(0, 4) != "WUP-" || code[5] != '-') return false;
            for (size_t i = 0; i < 4; ++i) {
                char c = code[6 + i];
                if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                if (c != words.front()[i]) return false;
            }
            return true;
        }

        static Rank wordRank(std::string_view name, std::string_view word, bool whole = false) {
            auto pos = name.find(word);
            if (pos == name.npos) return Rank::None;
            for (; pos != name.npos; pos = name.find(word, pos + 1)) {
                if (pos && name[pos - 1] != ' ') continue;
                const auto end = pos + word.size();
                if (!whole || end == name.size() || name[end] == ' ') return Rank::Word;
            }
            return Rank::Substring;
        }

        // Accept "mk8" for "Mario Kart 8" or the initials of a subtitle.
        static bool hasInitials(std::string_view name, std::string_view key) {
            for (size_t pos = 1; pos < name.size(); ++pos) {
                if (name[pos - 1] != ' ' || name[pos] != key.front()) continue;
                size_t cursor = pos;
                size_t i      = 1;
                for (; i < key.size(); ++i) {
                    cursor = name.find(' ', cursor);
                    if (cursor == name.npos || ++cursor == name.size() || name[cursor] != key[i]) break;
                }
                if (i == key.size()) return true;
            }
            return false;
        }
    };

    // The index is in name order. Best match groups all hits by rank
    // then system/game. A-Z only groups hits with identical names. Both
    // score each title once, preserving the original order for ties.
    template<class Library, class Score>
    std::vector<uint64_t> rankedSearch(const Library &library, Score score, bool alphabetical = false) {
        const auto &titles = library.searchTitles();
        std::vector<uint64_t> ids, sorted;
        std::vector<uint8_t> ranks;
        ids.reserve(titles.size());
        ranks.reserve(titles.size());
        size_t first = 0;
        bool ordered = true;
        auto finish  = [&]() {
            if (!ordered) {
                std::array<size_t, 2 * static_cast<size_t>(Rank::None)> offsets{};
                for (size_t i = first; i < ids.size(); ++i) ++offsets[ranks[i]];
                size_t next = 0;
                for (auto &offset : offsets) {
                    const auto count = offset;
                    offset           = next;
                    next += count;
                }
                sorted.resize(ids.size() - first);
                for (size_t i = first; i < ids.size(); ++i) sorted[offsets[ranks[i]]++] = ids[i];
                if (!first && !alphabetical) {
                    ids.swap(sorted);
                } else {
                    std::copy(sorted.begin(), sorted.end(), ids.begin() + first);
                }
                ordered = true;
            }
            first = ids.size();
        };
        for (const auto &title : titles) {
            if (alphabetical && !title.sameName) finish();
            const auto rank = score(title.id);
            if (rank == Rank::None) continue;
            const uint8_t bucket = 2 * static_cast<uint8_t>(rank) + !title.system;
            if (ids.size() > first && bucket < ranks.back()) ordered = false;
            ids.push_back(title.id);
            ranks.push_back(bucket);
        }
        finish();
        return ids;
    }

    enum class Move { Left,
                      Right,
                      Down,
                      Up,
                      PreviousPage,
                      NextPage };

    class Layout {
    public:
        const std::vector<uint64_t> &ids() const {
            return titles;
        }

        //! The matches can change even when the alphabetical order stays the same.
        bool replace(std::vector<uint64_t> next) {
            if (titles == next) {
                return false;
            }
            titles.swap(next);
            return true;
        }

        int32_t offset(uint64_t titleId, int32_t hint = -1) const {
            if (hint >= 0 && (size_t) hint < titles.size() && titles[hint] == titleId) return hint;
            auto it = std::find(titles.begin(), titles.end(), titleId);
            return it == titles.end() ? -1 : (int32_t) (it - titles.begin());
        }

        uint64_t choose(uint64_t preferred, uint64_t fallback = 0) const {
            if (preferred != 0 && offset(preferred) >= 0) {
                return preferred;
            }
            if (fallback != 0 && offset(fallback) >= 0) {
                return fallback;
            }
            return titles.empty() ? 0 : titles.front();
        }

        //! After a move, try the moved title, its former neighbor or its
        //! destination folder in caller-supplied order, then the old focus.
        uint64_t chooseFrom(const std::vector<uint64_t> &preferred, uint64_t fallback) const {
            for (auto id : preferred) {
                if (offset(id) >= 0) {
                    return id;
                }
            }
            return choose(fallback);
        }

        uint64_t neighborOf(uint64_t titleId) const {
            const auto slot = offset(titleId);
            if (slot < 0 || titles.size() < 2) {
                return 0;
            }
            return (size_t) slot + 1 < titles.size() ? titles[slot + 1] : titles[slot - 1];
        }

        //! Keep one page for the empty grid, and no trailing blank page.
        uint32_t pageCount() const {
            return titles.empty() ? 1 : 1 + (titles.size() - 1) / PER_PAGE;
        }

        bool onPage(uint64_t id, int32_t page, int32_t hint = -1) const {
            int32_t slot = offset(id, hint);
            return slot >= 0 && slot / PER_PAGE == page;
        }

        // Activation must match the exact displayed slot. Unlike offset(), a
        // hint that became stale is never repaired by finding the ID elsewhere.
        bool occupies(uint64_t id, int32_t slot, int32_t page) const {
            return id && slot >= 0 && (size_t) slot < titles.size() && slot / PER_PAGE == page && titles[slot] == id;
        }

        //! All views are compact. Clamp to the closest occupied slot when the last
        //! row or page is short, without wrapping around the library.
        uint64_t move(uint64_t selected, Move direction) const {
            const int32_t target = moveSlot(offset(selected), direction);
            return target < 0 ? 0 : titles[target];
        }

        int32_t moveSlot(int32_t index, Move direction) const {
            if (index < 0 || (size_t) index >= titles.size()) return -1;
            int32_t target = index;
            int32_t column = index % COLS;
            int32_t row    = (index % PER_PAGE) / COLS;
            switch (direction) {
                case Move::Left:
                    target -= column == 0 ? PER_PAGE - COLS + 1 : 1;
                    break;
                case Move::Right:
                    if (column == COLS - 1) {
                        // Enter at the left edge, even when this row is missing
                        // on the last page. Left can then cross straight back.
                        const int32_t next = (index / PER_PAGE + 1) * PER_PAGE;
                        if ((size_t) next >= titles.size()) return -1;
                        const int32_t lastRow = ((int32_t) titles.size() - 1 - next) / COLS;
                        target                = next + std::min(row, lastRow) * COLS;
                    } else {
                        ++target;
                    }
                    break;
                case Move::Down:
                    if (row == ROWS - 1 || index - column + COLS >= (int32_t) titles.size()) {
                        return -1;
                    }
                    target += COLS;
                    break;
                case Move::Up:
                    if (row == 0) {
                        return -1;
                    }
                    target -= COLS;
                    break;
                case Move::PreviousPage:
                    target -= PER_PAGE;
                    break;
                case Move::NextPage:
                    target += PER_PAGE;
                    break;
            }
            if (target < 0 || target / PER_PAGE * PER_PAGE >= (int32_t) titles.size()) {
                return -1;
            }
            target = std::min(target, (int32_t) titles.size() - 1);
            return index == target ? -1 : target;
        }

    private:
        std::vector<uint64_t> titles;
    };
} // namespace GamePicker
