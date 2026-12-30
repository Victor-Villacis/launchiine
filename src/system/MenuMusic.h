#pragma once
#include <cstdint>
class GuiSound;

namespace MenuMusic {
    GuiSound *bundled(const uint8_t *data, int length);
    GuiSound *custom(const char *path);
    void report();
} // namespace MenuMusic
