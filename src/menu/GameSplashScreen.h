#pragma once

#include "game/GameList.h"
#include <gui/GuiFrame.h>
#include <gui/GuiImage.h>

class GameSplashScreen : public GuiFrame, public sigslot::has_slots<> {
public:
    GameSplashScreen(int32_t w, int32_t h, gameInfo *info, bool onTV);

    virtual ~GameSplashScreen();

    void OnSplashScreenFadeInDone(GuiElement *element);

    virtual void draw(CVideo *v);

    bool complete() const { return frameCounter >= 3; }

private:
    GuiImage bgImageColor;
    GuiImageData *splashScreenData = nullptr;
    bool launchGame                = false;
    uint32_t frameCounter          = 0;
};
