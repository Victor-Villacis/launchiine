#pragma once

#include <gui/GuiImage.h>

class GameIcon : public GuiImage {
public:
    explicit GameIcon(GuiImageData *preloadImage);
    void setSelected(bool enable) { selected = enable; }
    void draw(CVideo *video) override;

private:
    bool selected = false;
};
