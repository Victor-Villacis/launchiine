#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Same coordinates for the renderer, GamePad and Wii Remote pointer.
class PageDots {
public:
    static constexpr int Y = 334;
    explicit PageDots(size_t count, float width) : count(count), spacing(count < 2 ? 0.0f : std::min(32.0f, width * 0.75f / (count - 1))) {}
    float x(size_t index) const { return (float(index) - 0.5f * (float(count) - 1)) * spacing; }
    static bool inBand(int y) { return y >= Y - 21 && y <= Y + 21; }
    int hit(int px, int py) const {
        if (!inBand(py) || spacing <= 0 || px < x(0) - spacing / 2 || px >= x(count - 1) + spacing / 2) return -1;
        return int(std::floor((px - x(0)) / spacing + 0.5f));
    }

private:
    size_t count;
    float spacing;
};
