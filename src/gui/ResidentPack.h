#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <utility>
#include <zlib.h>

namespace Plaza {
    // One bounded, read-only file. The renderer never parses an arbitrary
    // source PNG or trusts file-controlled texture dimensions.
    struct ResidentPack {
        static constexpr uint32_t CAPACITY = 8, HEADER = 12, SCENE_BYTES = 4;
        static constexpr uint32_t IMAGE_BYTES = 18 + 64 * 96 * 4;
        static constexpr uint32_t LIMIT       = HEADER + SCENE_BYTES + CAPACITY * IMAGE_BYTES;
        static constexpr char PATH[]          = "fs:/vol/external01/wiiu/launchiine/residents.lpr";

        using Buffer = std::unique_ptr<uint8_t, decltype(&std::free)>;
        Buffer bytes{nullptr, &std::free};
        unsigned count = 0;
        // Keep scene settings after the loader releases the uploaded image data.
        unsigned world = 0;
        bool still     = false;

    private:
        static uint32_t word(const uint8_t *p) {
            return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
        }

        static unsigned imageStart(uint8_t version) {
            return version == '1' ? HEADER : HEADER + SCENE_BYTES;
        }

        // One complete zlib stream. With the full input and output available,
        // Z_FINISH can avoid allocating a second sliding-window buffer.
        static bool inflateExactly(const uint8_t *source, unsigned size, uint8_t *dest, unsigned length) {
            z_stream stream{};
            if (inflateInit(&stream) != Z_OK) return false;
            stream.next_in   = const_cast<Bytef *>(source);
            stream.avail_in  = size;
            stream.next_out  = dest;
            stream.avail_out = length;
            const bool ok    = inflate(&stream, Z_FINISH) == Z_STREAM_END && !stream.avail_in && !stream.avail_out;
            inflateEnd(&stream);
            return ok;
        }

        // Normalize LPR3 to LPR2 in the existing file worker. The count and
        // fixed sprite size bound the output before any allocation or decode.
        static unsigned parse(const uint8_t *p, size_t size, Buffer &decoded) {
            if (!p || size < HEADER || size > LIMIT || std::memcmp(p, "LPR", 3)) return 0;
            if (p[3] != '1' && p[3] != '2' && p[3] != '3') return 0;
            const auto n     = word(p + 4);
            const auto start = imageStart(p[3]);
            if (!n || n > CAPACITY || size <= start) return 0;
            if (start > HEADER && (p[12] > 3 || p[13] > 1 || p[14] || p[15])) return 0;
            const auto length = start + n * IMAGE_BYTES;
            if (p[3] == '3') {
                if (size >= length) return 0;
                decoded.reset(static_cast<uint8_t *>(std::malloc(length)));
                if (!decoded || !inflateExactly(p + start, size - start, decoded.get() + start, length - start)) return 0;
                std::memcpy(decoded.get(), p, start);
                decoded.get()[3] = '2';
                p                = decoded.get();
            } else if (size != length)
                return 0;
            if (word(p + 8) != crc32(0, p + HEADER, length - HEADER)) return 0;
            constexpr uint8_t tga[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 96, 0, 32, 40};
            for (unsigned i = 0; i < n; ++i) {
                auto *image = p + start + i * IMAGE_BYTES;
                if (std::memcmp(image, tga, sizeof(tga))) return 0;
                bool visible = false;
                for (unsigned a = 21; a < IMAGE_BYTES; a += 4) {
                    if (image[a]) {
                        visible = true;
                        break;
                    }
                }
                if (!visible) return 0;
            }
            return n;
        }

    public:
        static unsigned validate(const uint8_t *p, size_t size) {
            Buffer decoded{nullptr, &std::free};
            return parse(p, size, decoded);
        }

        // Consume the DMA buffer on every path. Only the decoded bytes survive
        // a successful LPR3 read. Raw packs keep their original allocation.
        static ResidentPack take(uint8_t *data, size_t size) {
            Buffer source{data, &std::free};
            ResidentPack pack;
            pack.count = parse(data, size, pack.bytes);
            if (!pack.count) return {};
            if (!pack.bytes) pack.bytes = std::move(source);
            if (data[3] != '1') {
                pack.world = data[HEADER];
                pack.still = data[HEADER + 1] != 0;
            }
            return pack;
        }

        const uint8_t *image(unsigned i) const {
            return bytes && i < count ? bytes.get() + imageStart(bytes.get()[3]) + i * IMAGE_BYTES : nullptr;
        }
    };
} // namespace Plaza
