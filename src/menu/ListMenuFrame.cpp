#include "ListMenuFrame.h"
#include "game/Sounds.h"
#include "game/Theme.h"
#include "gui/RawImage.h"
#include "resources/Resources.h"
#include "utils/logger.h"
#include <algorithm>
#include <gui/GuiImageData.h>

namespace {
    //! layout units; the textures are 1.5x for 1080p
    constexpr float TEX_SCALE   = 1.0f / 1.5f;
    constexpr int32_t ROW_W     = 560;
    constexpr int32_t ROW_H     = 62;
    constexpr int32_t ROW_GAP   = 14;
    constexpr int32_t MAX_ROWS  = 6; // more than that does not fit, the list scrolls with the selection
    constexpr int32_t NOTE_H    = 30;
    constexpr int32_t HEADER_H  = 64;
    constexpr int32_t BOTTOM_H  = 40;
    constexpr int32_t BACK_H    = 56;
    constexpr int32_t PADDING   = 24;
    constexpr int32_t BACK_GAP  = 30;
    constexpr int32_t PREVIEW_W = 512;
    constexpr int32_t PREVIEW_H = 288;

    GX2Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        GX2Color c;
        c.r = r;
        c.g = g;
        c.b = b;
        c.a = a;
        return c;
    }

    constexpr int32_t panelHeight(size_t count) {
        int32_t rows = (int32_t) std::min<size_t>(count, MAX_ROWS);
        int32_t list = rows ? rows * (ROW_H + ROW_GAP) - ROW_GAP : 0;
        return HEADER_H + PADDING + list + BACK_GAP + BACK_H + PADDING;
    }

    static_assert(panelHeight(MAX_ROWS) + 2 * NOTE_H <= 700);
    static_assert(panelHeight(2) + 2 * NOTE_H + PREVIEW_H + ROW_GAP <= 700);
} // namespace

GuiImage *ListMenuFrame::Artwork::load(const std::string &name, int32_t width, int32_t height) {
    if (name.empty()) {
        return nullptr;
    }
    data.reset(Resources::GetImageData(name.c_str()));
    if (!data || !data->getTexture() || data->getWidth() <= 0 || data->getHeight() <= 0) {
        return nullptr;
    }
    image = std::make_unique<GuiImage>(data.get());
    image->setScaleX((float) width / data->getWidth());
    image->setScaleY((float) height / data->getHeight());
    image->setAlignment(ALIGN_CENTER | ALIGN_MIDDLE);
    return image.get();
}

ListMenuFrame::ListMenuFrame(int32_t w, int32_t h, const std::string &title, const MenuActions &menu, int32_t initialSelection, const ScreenElements::DialogImages<GuiImageData> &panel, const Shelf::Images *images)
    : GuiFrame(w, h),
      dim(w, h, rgba(40, 46, 52, 120)),
      panelTop(panel.top), panelMid(panel.middle), panelBottom(panel.bottom), selectImage(panel.selection),
      titleText(title.c_str(), 30, glm::vec4(1.0f)),
      detailText(menu.detail.c_str(), 23, Theme::textStrong()), hintText(menu.hint.c_str(), 22, Theme::textMuted()),
      backImage(panel.back), backText("Back", 30, glm::vec4(1.0f)), backButton(ROW_W, BACK_H),
      touchTrigger(GuiTrigger::CHANNEL_1, GuiTrigger::VPAD_TOUCH),
      wpadTouchTrigger(GuiTrigger::CHANNEL_2 | GuiTrigger::CHANNEL_3 | GuiTrigger::CHANNEL_4 | GuiTrigger::CHANNEL_5, GuiTrigger::BUTTON_A),
      upTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_UP | GuiTrigger::STICK_L_UP, true),
      downTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_DOWN | GuiTrigger::STICK_L_DOWN, true),
      aTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_A, true),
      bTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_B, true),
      upButton(w, h), downButton(w, h), confirmButton(w, h), cancelButton(w, h) {

    if (menu.shelf && images) {
        shelf = std::make_unique<Shelf::View>(title, menu.detail, menu.shelf, *images);
        append(shelf.get());
        return;
    }
    append(&dim);

    const bool hasPreview = !menu.illustration.empty() && menu.size() <= 2;
    auto *preview         = hasPreview ? illustration.load(menu.illustration, PREVIEW_W, PREVIEW_H) : nullptr;
    const bool missing    = hasPreview && !preview;
    if (missing) {
        detailText.setText("Preview unavailable");
    }
    const bool showDetail  = missing || !menu.detail.empty();
    const int32_t notes    = (showDetail + !menu.hint.empty()) * NOTE_H;
    const bool posterSpace = menu.coverPreview && menu.size() <= 2;
    contentHeight          = notes + (preview || posterSpace ? PREVIEW_H + ROW_GAP : 0);

    //! panel: header, a middle stretched to the height, rounded bottom
    float height = (float) panelHeight(menu.size()) + contentHeight;
    float top    = height * 0.5f;
    panelTop.setScale(TEX_SCALE);
    panelTop.setPosition(0, top - HEADER_H * 0.5f);
    panelBottom.setScale(TEX_SCALE);
    panelBottom.setPosition(0, -top + BOTTOM_H * 0.5f);
    float midHeight = height - HEADER_H - BOTTOM_H + 2.0f;
    panelMid.setScaleX(TEX_SCALE);
    panelMid.setScaleY(midHeight / panelMid.getHeight());
    panelMid.setPosition(0, (top - HEADER_H + (-top + BOTTOM_H)) * 0.5f);
    append(&panelMid);
    append(&panelTop);
    append(&panelBottom);

    titleText.setPosition(0, top - HEADER_H * 0.5f);
    titleText.setMaxWidth(ROW_W + 20, GuiText::DOTTED);
    append(&titleText);

    float noteY  = top - HEADER_H - PADDING * 0.5f - NOTE_H * 0.5f;
    auto addLine = [&](GuiText &line) {
        line.setMaxWidth(ROW_W, GuiText::DOTTED);
        line.setPosition(0, noteY);
        append(&line);
        noteY -= NOTE_H;
    };
    if (showDetail) addLine(detailText);
    if (!menu.hint.empty()) addLine(hintText);
    posterY = top - HEADER_H - PADDING - notes - PREVIEW_H * 0.5f;
    if (preview) {
        preview->setPosition(0, posterY);
        append(preview);
    }

    options.reserve(menu.size());
    for (size_t i = 0; i < menu.size(); i++) {
        options.emplace_back();
        auto &option      = options.back();
        option.button     = new GuiButton(ROW_W, ROW_H);
        option.background = new GuiImage(panel.row);
        option.background->setScale(TEX_SCALE);
        option.button->setImage(option.background);
        option.text = new GuiText(menu.label(i).c_str(), 30, Theme::textStrong());
        if (auto *thumbnail = option.thumbnail.load(menu.thumbnail(i), 96, 54)) {
            thumbnail->setPosition(-215, 0);
            option.button->setIcon(thumbnail);
            option.text->setPosition(52, 0);
            option.text->setMaxWidth(412, GuiText::DOTTED);
        } else {
            option.text->setMaxWidth(ROW_W - 30, GuiText::DOTTED);
        }
        option.button->setLabel(option.text);
        option.button->setTrigger(&touchTrigger);
        option.button->setTrigger(&wpadTouchTrigger);
        option.button->clicked.connect(this, &ListMenuFrame::OnOptionClick);
        append(option.button);
    }

    backImage.setScale(TEX_SCALE);
    backButton.setImage(&backImage);
    backButton.setLabel(&backText);
    backButton.setPosition(0, -top + PADDING + BACK_H * 0.5f);
    backButton.setTrigger(&touchTrigger);
    backButton.setTrigger(&wpadTouchTrigger);
    backButton.clicked.connect(this, &ListMenuFrame::OnCancel);
    append(&backButton);

    selectImage.setScale(TEX_SCALE);
    append(&selectImage);

    upButton.setTrigger(&upTrigger);
    upButton.clicked.connect(this, &ListMenuFrame::OnMove);
    append(&upButton);
    downButton.setTrigger(&downTrigger);
    downButton.clicked.connect(this, &ListMenuFrame::OnMove);
    append(&downButton);
    confirmButton.setTrigger(&aTrigger);
    confirmButton.clicked.connect(this, &ListMenuFrame::OnConfirm);
    append(&confirmButton);
    cancelButton.setTrigger(&bTrigger);
    cancelButton.clicked.connect(this, &ListMenuFrame::OnCancel);
    append(&cancelButton);

    select(initialSelection);
    if (!menu.silent) Sounds::play(Sounds::Id::Menu);
}

bool ListMenuFrame::setCover(uint32_t w, uint32_t h, const uint16_t *pixels) {
    if (poster || !w || !h || !pixels) return false;
    try {
        auto image = std::make_unique<RawImage>(w, h, pixels);
        if (!image->isValid()) return false;
        image->setScale(std::min(float(PREVIEW_W) / w, float(PREVIEW_H) / h));
        image->setPosition(0, posterY);
        append(image.get());
        poster = image.release();
        return true;
    } catch (const std::bad_alloc &) {
        return false;
    }
}

ListMenuFrame::~ListMenuFrame() {
    if (shelf) remove(shelf.get());
    // The complete dialog is already retired through AsyncExecutor.
    if (poster) {
        remove(poster);
        delete poster;
    }
    if (illustration.image) {
        remove(illustration.image.get());
    }
    // Detach each button and destroy it before its icon goes out of scope.
    for (auto &option : options) {
        remove(option.button);
        delete option.button;
        delete option.background;
        delete option.text;
    }
    options.clear();
}

void ListMenuFrame::select(int32_t index) {
    int32_t count = (int32_t) options.size();
    //! 0..count-1 are the options, count is the Back button
    selected = std::max(0, std::min(index, count));

    //! show a window of MAX_ROWS rows that contains the selection
    int32_t focus = std::min(selected, count - 1);
    int32_t first = 0;
    if (count > MAX_ROWS) {
        first = std::min(std::max(0, focus - MAX_ROWS / 2), count - MAX_ROWS);
    }
    int32_t rows = std::min(count, MAX_ROWS);
    float top    = (panelHeight(options.size()) + contentHeight) * 0.5f - contentHeight - HEADER_H - PADDING;

    for (int32_t i = 0; i < count; i++) {
        bool visible = i >= first && i < first + rows;
        options[i].button->setVisible(visible);
        if (visible) {
            options[i].button->clearState(GuiElement::STATE_DISABLED);
        } else {
            options[i].button->setState(GuiElement::STATE_DISABLED);
        }
        options[i].button->setPosition(0, top - (i - first) * (ROW_H + ROW_GAP) - ROW_H * 0.5f);
    }

    //! cyan corner brackets around the selection
    if (selected < count) {
        selectImage.setScaleY(TEX_SCALE);
        selectImage.setPosition(0, options[selected].button->getOffsetY());
    } else {
        selectImage.setScaleY(TEX_SCALE * (BACK_H + 24.0f) / (ROW_H + 24.0f));
        selectImage.setPosition(0, backButton.getOffsetY());
    }
}

void ListMenuFrame::OnOptionClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    for (int32_t i = 0; i < (int32_t) options.size(); i++) {
        if (options[i].button == button && options[i].button->isVisible()) {
            select(i);
            OnConfirm(nullptr, controller, trigger);
            return;
        }
    }
}

void ListMenuFrame::OnMove(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    int32_t before = selected;
    select(button == &upButton ? selected - 1 : selected + 1);
    if (selected != before) {
        Sounds::play(Sounds::Id::Select);
    }
}

void ListMenuFrame::OnConfirm(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    if (trigger == &aTrigger && controller->data.validPointer && !(controller->chan & GuiTrigger::CHANNEL_1)) {
        return; // A pointed at the TV is handled only by the row under the cursor.
    }
    if (selected >= (int32_t) options.size()) {
        OnCancel(button, controller, trigger); // Back
        return;
    }
    if (done || options.empty()) {
        return;
    }
    done = true;
    Sounds::play(Sounds::Id::Open);
    optionChosen(this, selected);
}

void ListMenuFrame::OnCancel(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    if (done) {
        return;
    }
    done = true;
    Sounds::play(Sounds::Id::Back);
    cancelled(this);
}
