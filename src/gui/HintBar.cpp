#include "HintBar.h"
#include "game/Theme.h"
#include <algorithm>
#include <cstring>
#include <gx2/registers.h>

namespace {
    using HintTargets::Action;
    using HintTargets::Y;
    constexpr float PANEL_SCALE = 0.55f;
    constexpr int KEY_SIZE      = 36;

    GX2Color bookColor() {
        const auto c = Theme::isDark() ? Theme::accent() : Theme::textStrong();
        return (GX2Color){(uint8_t) (255 * c.r), (uint8_t) (255 * c.g), (uint8_t) (255 * c.b), 255};
    }

    struct Hint {
        const char *key;
        const char *label;
    };

    Hint hint(Action action, bool remote, bool folder, const Controllers::Device &pad) {
        using Controllers::Button;
        switch (action) {
            case Action::Start:
                return {remote ? "A" : pad.key(Button::A), folder ? "Open" : "Start"};
            case Action::Organize:
                return {remote ? "2" : pad.key(Button::Y), "Organize"};
            case Action::Search:
                return {pad.key(Button::Plus), "Search"};
            case Action::Menu:
                return {remote ? "B" : pad.key(Button::ZL), "Menu"};
            case Action::Quick:
                return {pad.key(Button::ZR), "Quick"};
            case Action::Swap:
                return {remote ? "1" : pad.key(Button::X), "Swap"};
            case Action::Pages:
                return {"-/+", "Pages"};
            default:
                return {"", ""};
        }
    }

    std::unique_ptr<GuiImage> artwork(GuiImageData *data) {
        if (!data || !data->getTexture() || data->getWidth() <= 0 || data->getHeight() <= 0) {
            return nullptr;
        }
        auto image = std::make_unique<GuiImage>(data);
        image->setAlignment(ALIGN_CENTERED);
        image->setScale(PANEL_SCALE);
        return image;
    }
} // namespace

HintBar::HintBar()
    : leftData(Resources::GetImageData("bubbleLeft.png"), &Resources::RemoveImageData),
      middleData(Resources::GetImageData("bubbleMid.png"), &Resources::RemoveImageData),
      rightData(Resources::GetImageData("bubbleRight.png"), &Resources::RemoveImageData),
      badgeData(Resources::GetImageData("buttonBadge.png"), &Resources::RemoveImageData),
      left(artwork(leftData.get())), middle(artwork(middleData.get())), right(artwork(rightData.get())), badge(artwork(badgeData.get())),
      book(5, 21, bookColor()), libraryLabel("Library", 22, Theme::textStrong()) {
    if (available()) {
        badge->setScaleY((float) KEY_SIZE / badgeData->getHeight());
        book.setAlignment(ALIGN_CENTERED);
        libraryLabel.setAlignment(ALIGN_CENTERED);
        libraryLabel.setPosition(HintTargets::LIBRARY_X + 16, Y);
        libraryLabel.setMaxWidth(89, GuiText::DOTTED);
    }
}

// Both controls borrow the same themed caps and strip. Place and tint each
// draw explicitly so fading the hints never fades the fixed Library button.
void HintBar::drawPanel(CVideo *video, float center, float halfMiddle, float opacity) {
    // Overlap the seams by one layout pixel to avoid gaps on the TV.
    middle->setScaleX((2 * halfMiddle + 2) / middleData->getWidth());
    middle->setPosition(center, Y);
    left->setPosition(center - halfMiddle - leftData->getWidth() * PANEL_SCALE * 0.5f, Y);
    right->setPosition(center + halfMiddle + rightData->getWidth() * PANEL_SCALE * 0.5f, Y);
    for (auto *image : {left.get(), middle.get(), right.get()}) {
        image->setAlpha(opacity);
        image->draw(video);
    }
}

bool HintBar::drawLibrary(CVideo *video) {
    if (!available()) return false;
    constexpr int center = HintTargets::LIBRARY_X;
    GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
    drawPanel(video, center, 36.0f, 1.0f);
    // Three book spines from one small quad.
    book.setAngle(0);
    for (int x : {center - 49, center - 41}) {
        book.setPosition(x, Y);
        book.draw(video);
    }
    book.setAngle(16);
    book.setPosition(center - 31, Y);
    book.draw(video);
    libraryLabel.draw(video);
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
    return true;
}

HintBar::Caption::Caption()
    : key("", 20, Theme::illustrated() ? Theme::accent() : Theme::textStrong()), label("", 21, Theme::textStrong()) {
    key.setAlignment(ALIGN_CENTERED);
    label.setAlignment(ALIGN_CENTERED);
}

void HintBar::Caption::place(int center, const char *button, const char *action) {
    constexpr int GAP  = 7;
    const auto length  = std::strlen(button);
    const int keyWidth = length > 3 ? (length > 6 ? 76 : 64) : length > 2 ? 54
                                                       : length == 2      ? 46
                                                                          : KEY_SIZE;
    width              = keyWidth;
    key.setFontSize(length > 3 ? 15 : length > 1 ? 17
                                                 : 20);
    key.setText(button);
    key.setMaxWidth(keyWidth - 8, GuiText::DOTTED);
    int limit = 2 * HintTargets::HALF_WIDTH - keyWidth - GAP;
    label.setFontSize(length > 6 ? 14 : length > 3 ? 16
                                                   : 21);
    label.setText(action);
    label.setMaxWidth(limit, GuiText::DOTTED);
    x = center - (std::min(label.getTextWidth(), limit) + GAP) * 0.5f;
    key.setPosition(x, Y + 1);
    label.setPosition(center + (keyWidth + GAP) * 0.5f, Y);
}

void HintBar::draw(CVideo *video, bool wiiRemote, bool folder, int alpha, int channel) {
    if (alpha <= 0 || !available()) {
        return;
    }
    const auto row   = HintTargets::layout(wiiRemote);
    const int layout = (wiiRemote ? 2 : 0) | (folder ? 1 : 0);
    const auto &pad  = Controllers::get(channel);
    if (layout != lastLayout || lastKeys != pad.labels) {
        lastKeys   = pad.labels;
        lastLayout = layout;
        for (int i = 0; i < row.count; ++i) {
            const auto item = hint(row.actions[i], wiiRemote, folder, pad);
            captions[i].place(row.center(i), item.key, item.label);
        }
    }

    float opacity = std::min(alpha, 255) / 255.0f;
    GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
    drawPanel(video, 0, row.count * HintTargets::PITCH * 0.5f - 14.0f, opacity);
    badge->setAlpha(opacity);
    for (int i = 0; i < row.count; ++i) {
        auto &item = captions[i];
        badge->setScaleX(item.width / badgeData->getWidth());
        badge->setPosition(item.x, Y);
        badge->draw(video);
        item.key.setAlpha(opacity);
        item.key.draw(video);
        item.label.setAlpha(opacity);
        item.label.draw(video);
    }
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
}
