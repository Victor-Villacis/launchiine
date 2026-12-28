#pragma once

#include <cstdint>
#include <cstring>
#include <string>

// Reject implausible source sizes before libgd allocates full resolution rows.
// The final RGB565 image is smaller, but even an inexpensive solid-color PNG
// can otherwise demand hundreds of MiB temporarily on the Wii U.
namespace CoverHeader {
    inline bool fits(uint32_t w, uint32_t h) {
        return w && h && w <= 8192 && h <= 8192 && w * h <= 12 * 1024 * 1024;
    }

    inline bool supported(const std::string &data, bool &png) {
        const auto *p  = reinterpret_cast<const uint8_t *>(data.data());
        const size_t n = data.size();
        auto u16       = [&](size_t i) -> uint32_t { return (p[i] << 8) | p[i + 1]; };
        png            = n >= 24 && !memcmp(p, "\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
        if (png) {
            return fits((u16(16) << 16) | u16(18), (u16(20) << 16) | u16(22));
        }
        if (n < 2 || u16(0) != 0xffd8) return false;
        // JPEG segments include the length field itself. Skip EXIF, comments,
        // tables and any embedded thumbnail until the first frame header.
        for (size_t i = 2; i < n;) {
            if (p[i] != 0xff) return false;
            while (i < n && p[i] == 0xff) ++i;
            if (n - i < 3) return false;
            auto marker = p[i++];
            auto len    = u16(i);
            if (marker == 0xda || marker == 0xd9 || len < 2 || len > n - i) return false;
            if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc) {
                return len >= 8 && fits(u16(i + 5), u16(i + 3));
            }
            i += len;
        }
        return false;
    }
} // namespace CoverHeader
