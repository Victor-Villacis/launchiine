#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// A cached icon is a view into a validated range of the LIC1 file. Aliasing
// ownership keeps that range live through worker replacement and deferred
// rendering. Newly read TGAs own their original vector with no second copy.
class IconBytes {
public:
    IconBytes() = default;
    IconBytes(const std::shared_ptr<uint8_t> &file, size_t offset, size_t size)
        : bytes(file, file.get() + offset), length(size) {}
    explicit IconBytes(std::vector<uint8_t> image) {
        const auto owner = std::make_shared<const std::vector<uint8_t>>(std::move(image));
        bytes            = std::shared_ptr<const uint8_t>(owner, owner->data());
        length           = owner->size();
    }

    explicit operator bool() const { return size() != 0; }
    const uint8_t *data() const { return bytes.get(); }
    // Moving a shared_ptr clears its owner but leaves the scalar length.
    size_t size() const { return bytes ? length : 0; }

    bool matches(const std::vector<uint8_t> &image) const {
        return image.size() == size() && std::equal(image.begin(), image.end(), data());
    }

private:
    std::shared_ptr<const uint8_t> bytes;
    size_t length = 0;
};
