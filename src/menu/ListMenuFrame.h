#pragma once

#include "MenuActions.h"
#include "ScreenElements.h"
#include "ShelfView.h"
#include "resources/Resources.h"
#include <gui/GuiButton.h>
#include <gui/GuiFrame.h>
#include <gui/GuiImage.h>
#include <gui/GuiText.h>
#include <gui/GuiTrigger.h>
#include <gui/sigslot.h>
#include <memory>
#include <string>
#include <vector>

/**
 * Small modal menu in the style of the Wii U Menu's dialogs: white panel with a dark header,
 * glossy option buttons, cyan corner brackets on the selection and a dark Back button.
 * D-pad / touch to choose, A to confirm, B (or Back) to cancel.
 */
class RawImage;
class ListMenuFrame : public GuiFrame, public sigslot::has_slots<> {
public:
    ListMenuFrame(int32_t w, int32_t h, const std::string &title, const MenuActions &menu, int32_t initialSelection, const ScreenElements::DialogImages<GuiImageData> &panel, const Shelf::Images *images);

    ~ListMenuFrame() override;

    bool hasCover() const { return poster != nullptr; }
    bool setCover(uint32_t width, uint32_t height, const uint16_t *pixels);
    void setDetail(const char *text) { detailText.setText(text); }
    void setKeys(const Controllers::Device &device, bool remote) {
        if (shelf) shelf->setKeys(device, remote);
        else
            backText.setText((std::string(device.key(Controllers::Button::B)) + "   Back").c_str());
    }

    //! index of the chosen option
    sigslot::signal2<ListMenuFrame *, int32_t> optionChosen;
    sigslot::signal1<ListMenuFrame *> cancelled;

private:
    void select(int32_t index);

    void OnOptionClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);
    void OnMove(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);
    void OnConfirm(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);
    void OnCancel(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    struct Artwork {
        GuiImage *load(const std::string &name, int32_t width, int32_t height);

        // Destroy the drawable before releasing its reference to the texture.
        std::unique_ptr<GuiImageData, decltype(&Resources::RemoveImageData)> data{nullptr, &Resources::RemoveImageData};
        std::unique_ptr<GuiImage> image;
    };

    struct Option {
        Artwork thumbnail;
        GuiImage *background = nullptr;
        GuiText *text        = nullptr;
        GuiButton *button    = nullptr;
    };

    std::unique_ptr<Shelf::View> shelf;
    bool done        = false;
    int32_t selected = 0; // options.size() is the Back button
    std::vector<Option> options;

    GuiImage dim;
    GuiImage panelTop, panelMid, panelBottom;
    GuiImage selectImage;
    GuiText titleText, detailText, hintText;
    Artwork illustration;
    RawImage *poster      = nullptr;
    float posterY         = 0;
    int32_t contentHeight = 0;
    GuiImage backImage;
    GuiText backText;
    GuiButton backButton;

    GuiTrigger touchTrigger;
    GuiTrigger wpadTouchTrigger;
    GuiTrigger upTrigger, downTrigger, aTrigger, bTrigger;
    GuiButton upButton, downButton, confirmButton, cancelButton;
};
