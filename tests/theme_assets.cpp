// Decode the actual flat PNG resources embedded by the Makefile.
#include "gui/SearchUi.h"
#include <cstdio>
#include <cstdlib>
#include <gd.h>
#include <iostream>
#include <memory>
#include <string>

namespace {
    using Image = std::unique_ptr<gdImage, decltype(&gdImageDestroy)>;

    [[noreturn]] void fail(const std::string &name, const char *problem) {
        std::cerr << name << ".png: " << problem << '\n';
        std::exit(1);
    }

    Image decode(const std::string &name) {
        auto path  = "../data/images/" + name + ".png";
        auto *file = std::fopen(path.c_str(), "rb");
        if (!file) fail(name, "missing asset");
        Image image(gdImageCreateFromPng(file), gdImageDestroy);
        std::fclose(file);
        if (!image) fail(name, "cannot decode PNG");
        return image;
    }

    Image checkSize(const std::string &name, int width, int height) {
        auto image = decode(name);
        if (gdImageSX(image.get()) != width || gdImageSY(image.get()) != height) fail(name, "unexpected dimensions");
        return image;
    }

    // The TV text layer relies on the background covering all previous pixels.
    void checkBackground(const std::string &name, int width, int height, bool indexed = false) {
        auto image = checkSize(name, width, height);
        if (indexed && gdImageTrueColor(image.get())) fail(name, "expected indexed backdrop");
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (gdTrueColorGetAlpha(gdImageGetTrueColorPixel(image.get(), x, y)) != gdAlphaOpaque) {
                    fail(name, "background must be opaque");
                }
            }
        }
    }

    // A prop must retain both the art and its transparent surroundings.
    void checkProp(const std::string &name, int width, int height) {
        auto image = checkSize(name, width, height);
        bool visible = false, clear = false;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const int alpha = gdTrueColorGetAlpha(gdImageGetTrueColorPixel(image.get(), x, y));
                visible |= alpha != gdAlphaTransparent;
                clear |= alpha == gdAlphaTransparent;
            }
        }
        if (!visible || !clear) fail(name, "prop lost artwork or transparency");
    }
} // namespace

int main() {
    for (const std::string name : {"plaza_market", "plaza_sky", "plaza_night"}) {
        checkBackground(name, 768, 432, true);
    }
    checkProp("plaza_sails", 104, 104);
    checkProp("plaza_airship_cozy", 126, 73);
    checkProp("plaza_wish_sky_lantern", 48, 82);

    for (const std::string id : {"light", "dark", "midnight", "retro90s"}) {
        // Hit regions should agree with the actual artwork across all four
        // themes. Include the inactive gaps between the three controls.
        const auto prefix = id == "light" ? "" : id + "_";
        auto strip = checkSize(prefix + "searchStrip", 1048, 68);
        checkSize(prefix + "searchEmpty", 588, 166);
        for (int x = 2; x < 1046; ++x) {
            const int alpha = gdTrueColorGetAlpha(gdImageGetTrueColorPixel(strip.get(), x, 34));
            const bool clickable = SearchUi::hit(x - 524, SearchUi::Y) != SearchUi::Action::None;
            // The rounded edges have a small antialiasing fringe.
            if (clickable ? alpha == gdAlphaTransparent : alpha == gdAlphaOpaque) {
                fail(prefix + "searchStrip", "search targets and artwork disagree");
            }
        }
        checkSize("thumb_" + id, 144, 81);
        checkSize("preview_" + id, 512, 288);
    }
    for (const std::string id : {"midnight", "retro90s"}) {
        checkBackground(id + "_background", 960, 540);
        checkBackground(id + "_infoBackground", 640, 360);
        checkSize("detail_" + id, 512, 288);
    }

    // Every control in tools/themes/controls.mjs occupies the original slot.
    for (const std::string name : {"tile", "tileSelected", "tileSelectedOverlay", "iconEmpty", "noGameIcon",
                                   "bubbleLeft", "bubbleMid", "bubbleRight", "bubblePointerDown", "bubblePointerUp",
                                   "dialogTop", "dialogMid", "dialogBottom", "dialogRow", "dialogBack", "dialogSelect",
                                   "folderBar", "folderBack", "folderWrench", "leftArrow", "rightArrow", "pageDot",
                                   "pageDotActive", "userFrame", "swapButton", "swapTvCorner", "buttonBadge", "updateBadge"}) {
        auto base = decode(name);
        int width = gdImageSX(base.get()), height = gdImageSY(base.get());
        for (auto prefix : {"midnight_", "retro90s_"}) {
            auto image = checkSize(prefix + name, width, height);
            if (name == "tileSelectedOverlay" &&
                gdTrueColorGetAlpha(gdImageGetTrueColorPixel(image.get(), width / 2, height / 2)) != gdAlphaTransparent) {
                fail(prefix + name, "selection overlay hides the game icon");
            }
        }
    }
    std::cout << "PASS libgd plaza scenes, theme controls, search targets, backgrounds, transparent selections and previews\n";
}
