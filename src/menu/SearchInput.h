#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace SearchInput {
    // Match the keyboard result limit and keep a separate terminator.
    constexpr size_t MAX_UNITS = 256;
    using Buffer               = std::array<char16_t, MAX_UNITS + 1>;

    // One invalid subsequence becomes one replacement character. Leave the
    // next unrelated byte for the next iteration, including an embedded NUL.
    inline uint32_t nextCodePoint(std::string_view &text) {
        const auto lead = static_cast<uint8_t>(text.front());
        text.remove_prefix(1);
        if (lead < 0x80) return lead;
        if (lead < 0xC2 || lead > 0xF4) return 0xFFFD;
        const int count = lead < 0xE0 ? 1 : lead < 0xF0 ? 2
                                                        : 3;
        uint32_t cp     = lead & (0x3F >> count);
        for (int i = 0; i < count; ++i) {
            if (text.empty()) return 0xFFFD;
            const auto byte = static_cast<uint8_t>(text.front());
            if ((byte & 0xC0) != 0x80) return 0xFFFD;
            text.remove_prefix(1);
            cp = (cp << 6) | (byte & 0x3F);
        }
        if ((count == 2 && cp < 0x800) || (count == 3 && cp < 0x10000) ||
            (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) return 0xFFFD;
        return cp;
    }

    inline size_t prefill(Buffer &out, std::string_view text, int32_t maxLength) {
        const size_t limit = maxLength < 0 ? MAX_UNITS : std::min(MAX_UNITS, static_cast<size_t>(maxLength));
        size_t used        = 0;
        while (used < limit && !text.empty() && text.front()) {
            uint32_t cp = nextCodePoint(text);
            if (cp >= 0x10000) {
                if (limit - used < 2) break;
                cp -= 0x10000;
                out[used++] = static_cast<char16_t>(0xD800 + (cp >> 10));
                cp          = 0xDC00 + (cp & 0x3FF);
            }
            out[used++] = static_cast<char16_t>(cp);
        }
        out[used] = 0;
        return used;
    }

    //! Input form text is UTF-16. Convert to UTF-8 so non ASCII names (é, ã, Japanese...) survive.
    inline std::string utf16ToUtf8(const char16_t *str, size_t maxLen) {
        std::string out;
        if (str == nullptr) {
            return out;
        }
        for (size_t i = 0; i < maxLen && str[i] != 0; ++i) {
            uint32_t cp = str[i];
            // surrogate pair
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < maxLen && str[i + 1] >= 0xDC00 && str[i + 1] <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (str[i + 1] - 0xDC00);
                ++i;
            } else if (cp >= 0xD800 && cp <= 0xDFFF) {
                cp = 0xFFFD;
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
        }
        return out;
    }
} // namespace SearchInput
