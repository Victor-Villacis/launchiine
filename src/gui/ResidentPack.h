#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <zlib.h>

namespace Plaza {
    // One bounded, read-only file. The renderer never parses an arbitrary
    // source PNG or trusts file-controlled texture dimensions.
    struct ResidentPack {
        static constexpr uint32_t CAPACITY = 8, HEADER = 12, SCENE_BYTES = 4;
        static constexpr uint32_t IMAGE_BYTES = 18 + 64 * 96 * 4;
        static constexpr uint32_t LIMIT       = HEADER + SCENE_BYTES + CAPACITY * IMAGE_BYTES;
        static constexpr char PATH[]          = "fs:/vol/external01/wiiu/launchiine/residents.lpr";

        std::unique_ptr<uint8_t, decltype(&std::free)> bytes{nullptr, &std::free};
        unsigned count = 0;
        // Keep scene settings after the loader releases the uploaded image data.
        unsigned world = 0;
        bool still     = false;

        static uint32_t word(const uint8_t *p) {
            return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
        }

        static unsigned prefixSize(uint8_t version) {
            return version == '2' ? SCENE_BYTES : 0;
        }

        static unsigned validate(const uint8_t *p, size_t size) {
            if (!p || size < HEADER || size > LIMIT || std::memcmp(p, "LPR", 3)) return 0;
            if (p[3] != '1' && p[3] != '2') return 0;
            const auto n      = word(p + 4);
            const auto prefix = prefixSize(p[3]);
            if (!n || n > CAPACITY || size != HEADER + prefix + n * IMAGE_BYTES) return 0;
            const auto *payload = p + HEADER;
            if (prefix && (payload[0] > 3 || payload[1] > 1 || payload[2] || payload[3])) return 0;
            if (word(p + 8) != crc32(0, payload, prefix + n * IMAGE_BYTES)) return 0;
            constexpr uint8_t tga[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 96, 0, 32, 40};
            for (unsigned i = 0; i < n; ++i) {
                auto *image = payload + prefix + i * IMAGE_BYTES;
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

        // Ownership of the aligned DMA buffer passes to the result on success.
        static ResidentPack take(uint8_t *data, size_t size) {
            ResidentPack pack;
            pack.bytes.reset(data);
            pack.count = validate(data, size);
            if (!pack.count) pack.bytes.reset();
            else if (prefixSize(data[3])) {
                pack.world = data[HEADER];
                pack.still = data[HEADER + 1] != 0;
            }
            return pack;
        }

        const uint8_t *image(unsigned i) const {
            return bytes && i < count ? bytes.get() + HEADER + prefixSize(bytes.get()[3]) + i * IMAGE_BYTES : nullptr;
        }
    };
} // namespace Plaza
