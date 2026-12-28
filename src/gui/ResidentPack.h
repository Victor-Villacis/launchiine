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
        static constexpr uint32_t CAPACITY = 8, HEADER = 12;
        static constexpr uint32_t IMAGE_BYTES = 18 + 64 * 96 * 4;
        static constexpr uint32_t LIMIT       = HEADER + CAPACITY * IMAGE_BYTES;
        static constexpr char PATH[]          = "fs:/vol/external01/wiiu/launchiine/residents.lpr";

        std::unique_ptr<uint8_t, decltype(&std::free)> bytes{nullptr, &std::free};
        unsigned count = 0;

        static uint32_t word(const uint8_t *p) {
            return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
        }

        static unsigned validate(const uint8_t *p, size_t size) {
            if (!p || size < HEADER || size > LIMIT || std::memcmp(p, "LPR1", 4)) return 0;
            const auto n = word(p + 4);
            if (!n || n > CAPACITY || size != HEADER + n * IMAGE_BYTES) return 0;
            const auto *payload = p + HEADER;
            if (word(p + 8) != crc32(0, payload, n * IMAGE_BYTES)) return 0;
            constexpr uint8_t tga[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 96, 0, 32, 40};
            for (unsigned i = 0; i < n; ++i) {
                auto *image = payload + i * IMAGE_BYTES;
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
            return pack;
        }

        const uint8_t *image(unsigned i) const {
            return bytes && i < count ? bytes.get() + HEADER + i * IMAGE_BYTES : nullptr;
        }
    };
} // namespace Plaza
