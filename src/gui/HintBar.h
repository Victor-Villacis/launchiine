#pragma once

#include "HintTargets.h"
#include "resources/Resources.h"
#include "system/Controllers.h"
#include <gui/GuiImage.h>
#include <gui/GuiText.h>
#include <memory>

// One strip follows the grid between the TV and GamePad. MainWindow owns
// visibility, input dispatch and the fade timer.
class HintBar {
public:
    HintBar();
    bool available() const { return left && middle && right && badge; }
    bool drawLibrary(CVideo *video);
    void draw(CVideo *video, bool wiiRemote, bool folder, int alpha, int channel = -1);

private:
    struct Caption {
        Caption();
        void place(int center, const char *button, const char *action);
        GuiText key, label;
        float x     = 0;
        float width = 0;
    };

    // Resources shares the grid's themed textures. Keep the references alive
    // until all four drawables have been destroyed.
    using Texture = std::unique_ptr<GuiImageData, decltype(&Resources::RemoveImageData)>;
    Texture leftData, middleData, rightData, badgeData;
    std::unique_ptr<GuiImage> left, middle, right, badge;
    void drawPanel(CVideo *video, float center, float halfMiddle, float opacity);
    GuiImage book;
    GuiText libraryLabel;
    std::array<Caption, 6> captions;
    Controllers::Labels lastKeys{};
    int lastLayout = -1;
};
