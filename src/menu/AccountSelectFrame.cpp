#include "AccountSelectFrame.h"
#include "game/Theme.h"
#include "utils/logger.h"
#include <gui/GuiController.h>
#include <gui/GuiTrigger.h>

namespace {
    constexpr int32_t ENTRY_W  = 170;
    constexpr int32_t ENTRY_H  = 210;
    constexpr int32_t MII_SIZE = 128;

    GX2Color backgroundColor() {
        uint8_t rgba[4];
        Theme::pickerBackground(rgba);
        GX2Color c;
        c.r = rgba[0];
        c.g = rgba[1];
        c.b = rgba[2];
        c.a = rgba[3];
        return c;
    }

    GX2Color placeholderColor() {
        uint8_t rgba[4];
        Theme::pickerPlaceholder(rgba);
        GX2Color c;
        c.r = rgba[0];
        c.g = rgba[1];
        c.b = rgba[2];
        c.a = rgba[3];
        return c;
    }
} // namespace

AccountSelectFrame::AccountSelectFrame(int32_t w, int32_t h, const std::vector<Accounts::Account> &accounts, uint8_t currentSlot, bool allowCancel)
    : GuiFrame(w, h),
      allowCancel(allowCancel),
      background(w, h, backgroundColor()),
      titleText("Who will be using the Wii U?", 46, Theme::textStrong()),
      hintText(allowCancel ? "A Select    B Cancel" : "A Select", 28, Theme::textMuted()) {

    append(&background);

    titleText.setAlignment(ALIGN_CENTER | ALIGN_TOP);
    titleText.setPosition(0, -60);
    append(&titleText);

    hintText.setAlignment(ALIGN_CENTER | ALIGN_BOTTOM);
    hintText.setPosition(0, 40);
    append(&hintText);

    //! layout: up to COLUMNS per row, rows centered
    int32_t count = (int32_t) accounts.size();
    int32_t rows  = (count + COLUMNS - 1) / COLUMNS;
    for (int32_t i = 0; i < count; i++) {
        const auto &account = accounts[i];
        Entry entry;
        entry.slot = account.slot;

        entry.button = new GuiButton(ENTRY_W, ENTRY_H);
        if (!account.miiTga.empty()) {
            entry.miiData = new GuiImageData(account.miiTga.data(), account.miiTga.size(), GX2_TEX_CLAMP_MODE_MIRROR);
        }
        if (entry.miiData && entry.miiData->getTexture()) {
            entry.miiImage = new GuiImage(entry.miiData);
            entry.miiImage->setAlignment(ALIGN_CENTER | ALIGN_TOP);
            entry.button->setImage(entry.miiImage);
        } else {
            entry.placeholder = new GuiImage(MII_SIZE, MII_SIZE, placeholderColor());
            entry.placeholder->setAlignment(ALIGN_CENTER | ALIGN_TOP);
            entry.button->setImage(entry.placeholder);
        }

        entry.nameText = new GuiText(account.name.c_str(), 30, Theme::textStrong());
        entry.nameText->setAlignment(ALIGN_CENTER | ALIGN_BOTTOM);
        entry.nameText->setMaxWidth(ENTRY_W, GuiText::DOTTED);
        entry.button->setLabel(entry.nameText);

        int32_t row   = i / COLUMNS;
        int32_t col   = i % COLUMNS;
        int32_t inRow = std::min(COLUMNS, count - row * COLUMNS);
        float x       = (col - (inRow - 1) / 2.0f) * (ENTRY_W + 20);
        float y       = ((rows - 1) / 2.0f - row) * (ENTRY_H + 30) - 10;
        entry.button->setAlignment(ALIGN_CENTER | ALIGN_MIDDLE);
        entry.button->setPosition(x, y);
        append(entry.button);

        if (account.slot == currentSlot) {
            selected = i;
        }
        entries.push_back(entry);
    }

    select(selected);
}

AccountSelectFrame::~AccountSelectFrame() {
    for (auto &entry : entries) {
        remove(entry.button);
        delete entry.button;
        delete entry.miiImage;
        delete entry.placeholder;
        delete entry.nameText;
        delete entry.miiData;
    }
    entries.clear();
}

void AccountSelectFrame::draw(CVideo *video) {
    GuiFrame::draw(video);
    input.presented();
}

void AccountSelectFrame::select(int32_t index) {
    if (entries.empty()) {
        return;
    }
    if (index < 0) {
        index = 0;
    }
    if (index >= (int32_t) entries.size()) {
        index = (int32_t) entries.size() - 1;
    }
    selected = index;
    for (int32_t i = 0; i < (int32_t) entries.size(); i++) {
        bool isSelected = i == selected;
        entries[i].button->setScale(isSelected ? 1.15f : 0.9f);
        entries[i].button->setAlpha(isSelected ? 1.0f : 0.6f);
        if (isSelected) {
            entries[i].nameText->setBlurGlowColor(5.0f, Theme::accent());
        } else {
            entries[i].nameText->setBlurGlowColor(0.0f, glm::vec4(0.0f));
        }
    }
}

void AccountSelectFrame::update(GuiController *controller) {
    if (!controller || done || !isVisible() || entries.empty()) return;
    using DialogInput::Action;
    const auto action = input.take<GuiTrigger>(*controller);
    if (action == Action::Cancel) return cancel();
    if (action == Action::Confirm) return confirm();
    if (action == Action::Point) {
        const auto &data = controller->data;
        for (int32_t i = 0; i < (int32_t) entries.size(); ++i) {
            if (!entries[i].button->isInside(data.x, data.y)) continue;
            if (i == selected) return confirm();
            return select(i);
        }
        return;
    }
    int32_t next = selected;
    if (action == Action::Left) --next;
    if (action == Action::Right) ++next;
    if (action == Action::Up) next -= COLUMNS;
    if (action == Action::Down) next += COLUMNS;
    if (next != selected && next >= 0 && next < (int32_t) entries.size()) select(next);
}

void AccountSelectFrame::confirm() {
    done = true;
    DEBUG_FUNCTION_LINE("Account slot %u chosen", entries[selected].slot);
    accountChosen(this, entries[selected].slot);
}

void AccountSelectFrame::cancel() {
    if (!allowCancel) return;
    done = true;
    cancelled(this);
}
