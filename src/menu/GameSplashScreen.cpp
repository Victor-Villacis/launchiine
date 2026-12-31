#include "GameSplashScreen.h"
#include "common/common.h"
#include "fs/FSUtils.h"
#include "utils/AsyncExecutor.h"
#include <vector>

GameSplashScreen::GameSplashScreen(int32_t w, int32_t h, gameInfo *info, bool onTV) : GuiFrame(w, h),
                                                                                      bgImageColor(w, h, (GX2Color){0, 0, 0, 0}) {
    bgImageColor.setImageColor((GX2Color){
                                       79, 153, 239, 255},
                               0);
    bgImageColor.setImageColor((GX2Color){
                                       79, 153, 239, 255},
                               1);
    bgImageColor.setImageColor((GX2Color){
                                       59, 159, 223, 255},
                               2);
    bgImageColor.setImageColor((GX2Color){
                                       59, 159, 223, 255},
                               3);
    append(&bgImageColor);

    std::string filepath = metaDirectoryFor(info) + (onTV ? "/bootTvTex.tga" : "/bootDrcTex.tga");
    // Only homebrew uses this splash. GuiImageData converts the bytes
    // synchronously, so the raw FS vector is already a suitable source.
    std::vector<uint8_t> raw;
    if (FSUtils::LoadFileRawFS(filepath.c_str(), raw) && !raw.empty()) {
        splashScreenData = new GuiImageData(raw.data(), raw.size(), GX2_TEX_CLAMP_MODE_MIRROR);
        if (splashScreenData && splashScreenData->getTexture() && splashScreenData->getHeight() > 0) {
            bgImageColor.setImageData(splashScreenData);
            bgImageColor.setScale(((float) h) / splashScreenData->getHeight());
        }
    }
    this->effectFinished.connect(this, &GameSplashScreen::OnSplashScreenFadeInDone);
}

void GameSplashScreen::OnSplashScreenFadeInDone(GuiElement *element) {
    // Count only frames drawn after the fade completes on this display.
    launchGame = true;
}

void GameSplashScreen::draw(CVideo *v) {
    GuiFrame::draw(v);
    if (launchGame && !complete()) ++frameCounter;
}

GameSplashScreen::~GameSplashScreen() {
    if (splashScreenData) {
        AsyncExecutor::pushForDelete(splashScreenData);
    }
}
