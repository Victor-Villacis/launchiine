#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// Pure picker logic used by both grids. No controller, graphics or filesystem calls.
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

        bool sameAs(const Query &other) const { return text == other.text && tag == other.tag; }

        bool matches(const std::string &normalizedName, uint64_t id, const std::string &productCode, const std::string &tags = {}) const {
            if (!tag.empty() && tags.find(tag) == std::string::npos) return false;
            if (titleId != 0 && titleId == id) {
                return true;
            }
            if (words.size() == 1 && words[0].size() == 4 && productCode.size() >= 10 && productCode.compare(0, 4, "WUP-") == 0 && productCode[5] == '-') {
                if (normalizeForSearch(productCode.substr(6, 4)) == " " + words[0] + " ") {
                    return true;
                }
            }
            for (const auto &word : words) {
                if (normalizedName.find(word) != std::string::npos) continue;
                // Keep partial names and numbers out of the platform index.
                // An explicit filter restricts the remaining words to names.
                if (!tag.empty() || word.size() < 3 || word.find_first_not_of("0123456789") == std::string::npos ||
                    tags.find(" " + word + " ") == std::string::npos) return false;
            }
            return true;
        }
    };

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

        int32_t offset(uint64_t titleId) const {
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

        bool onPage(uint64_t id, int32_t page) const {
            int32_t slot = offset(id);
            return slot >= 0 && slot / PER_PAGE == page;
        }

        //! All views are compact. Clamp to the closest occupied slot when the last
        //! row or page is short, without wrapping around the library.
        uint64_t move(uint64_t selected, Move direction) const {
            int32_t index = offset(selected);
            if (index < 0) {
                return 0;
            }
            int32_t target = index;
            int32_t column = index % COLS;
            int32_t row    = (index % PER_PAGE) / COLS;
            switch (direction) {
                case Move::Left:
                    target -= column == 0 ? PER_PAGE - COLS + 1 : 1;
                    break;
                case Move::Right:
                    target += column == COLS - 1 ? PER_PAGE - COLS + 1 : 1;
                    break;
                case Move::Down:
                    if (row == ROWS - 1 || index - column + COLS >= (int32_t) titles.size()) {
                        return 0;
                    }
                    target += COLS;
                    break;
                case Move::Up:
                    if (row == 0) {
                        return 0;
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
                return 0;
            }
            target = std::min(target, (int32_t) titles.size() - 1);
            return index == target ? 0 : titles[target];
        }

    private:
        std::vector<uint64_t> titles;
    };
} // namespace GamePicker
