// Optional codec test with the system libgd and generated images. No downloads.
#include "catalog_platform.h"
#include "game/GameDb.cpp"
#include <iostream>

int main() {
    auto encoded = [](gdImagePtr image, bool png) {
        int bytes = 0;
        void *data = png ? gdImagePngPtr(image, &bytes) : gdImageJpegPtr(image, &bytes, 95);
        assert(data && bytes > 0);
        std::string result((char *) data, bytes);
        gdFree(data);
        gdImageDestroy(image);
        return result;
    };
    // Unlike JPEG, a small PNG can have a palette and no true-color rows.
    auto palette = gdImageCreate(160, 224);
    assert(palette);
    gdImageColorAllocate(palette, 0, 255, 0);
    auto png = encoded(palette, true);
    auto small = jpegToCover(png);
    assert(small && small->width == 160 && small->height == 224);
    assert(small->pixels.front() == 0x07e0 && small->pixels.back() == 0x07e0);
    saveCover("roundtrip", *small);
    auto cached = loadCover("roundtrip");
    assert(cached && cached->pixels == small->pixels);

    auto full = gdImageCreateTrueColor(1430, 800);
    assert(full);
    gdImageFilledRectangle(full, 0, 0, 749, 799, 0xff0000);
    gdImageFilledRectangle(full, 750, 0, 1429, 799, 0x0000ff);
    auto box = jpegToCover(encoded(full, false), true);
    assert(box && box->width == 480 && box->height == 564);
    assert(box->pixels[box->pixels.size() / 2 + 240] == 0x001f);
    assert(!jpegToCover("invalid"));
    std::cout << "PASS libgd palette PNG, RGB565 cache, JPEG crop and resize\n";
}
