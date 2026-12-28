#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include <zlib.h>

// GameTDB serves a ZIP with one XML member. Validate sizes, offsets and CRC
// before accepting records, including when the size is in the central directory.
namespace CatalogArchive {
    template<typename OnChunk, typename Cancelled>
    bool read(const std::string &zip, OnChunk chunk, Cancelled cancelled) {
        auto u16 = [&](size_t p) { return (uint32_t) (uint8_t) zip[p] | ((uint32_t) (uint8_t) zip[p + 1] << 8); };
        auto u32 = [&](size_t p) { return u16(p) | (u16(p + 2) << 16); };
        if (zip.size() < 30 || u32(0) != 0x04034b50 || (u16(6) & 1)) {
            return false;
        }
        const auto method = u16(8);
        size_t data       = 30 + u16(26) + u16(28);
        size_t sizes      = 14;
        if (u16(6) & 8) {
            const size_t end = zip.rfind(std::string("PK\x05\x06", 4));
            if (end == std::string::npos || zip.size() - end < 22) {
                return false;
            }
            size_t cd = u32(end + 16);
            if (cd > end || end - cd < 46 || u32(cd) != 0x02014b50 || u32(cd + 42) != 0) {
                return false;
            }
            sizes = cd + 16;
        }
        uint32_t expected = u32(sizes), compressed = u32(sizes + 4), length = u32(sizes + 8);
        if (!length || length > 64 * 1024 * 1024 || data > zip.size() || compressed > zip.size() - data || cancelled()) {
            return false;
        }
        auto *source                = (Bytef *) zip.data() + data;
        constexpr size_t BLOCK_SIZE = 128 * 1024;
        if (method == 0) {
            if (compressed != length) {
                return false;
            }
            uint32_t crc = 0;
            for (size_t pos = 0; pos < length; pos += BLOCK_SIZE) {
                size_t count = std::min(BLOCK_SIZE, length - pos);
                if (cancelled() || !chunk(zip.data() + data + pos, count)) {
                    return false;
                }
                crc = crc32(crc, source + pos, count);
            }
            return crc == expected;
        }
        z_stream stream{};
        if (method != 8 || inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
            return false;
        }
        stream.next_in  = source;
        stream.avail_in = compressed;
        std::vector<char> block(BLOCK_SIZE);
        uint32_t crc = 0;
        bool ok      = false;
        while (!cancelled()) {
            stream.next_out  = (Bytef *) block.data();
            stream.avail_out = block.size();
            int result       = inflate(&stream, Z_NO_FLUSH);
            size_t size      = block.size() - stream.avail_out;
            if ((result != Z_OK && result != Z_STREAM_END) || stream.total_out > length || !chunk(block.data(), size)) {
                break;
            }
            crc = crc32(crc, (const Bytef *) block.data(), size);
            if (result == Z_STREAM_END) {
                ok = stream.total_out == length && stream.avail_in == 0 && crc == expected;
                break;
            }
        }
        inflateEnd(&stream);
        return ok;
    }
} // namespace CatalogArchive
