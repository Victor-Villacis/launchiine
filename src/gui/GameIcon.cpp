#include "GameIcon.h"
#include "GameIconModel.h"
#include "resources/Resources.h"
#include <gui/video/CVideo.h>
#include <gui/video/shaders/Shader3D.h>
#include <gx2/mem.h>

namespace {
    // GX2 takes raw pointers. These aligned arrays live for the whole process,
    // are never modified and are shared by both grids and the details screen.
    static_assert(64 % GX2_VERTEX_BUFFER_ALIGNMENT == 0);
    constexpr uint32_t vertexCount = sizeof(cfGameIconPosVtxs) / Shader3D::cuVertexAttrSize;
    static_assert(vertexCount % 4 == 0);
    static_assert(vertexCount * Shader3D::cuTexCoordAttrSize == sizeof(cfGameIconTexCoords));
    const glm::mat4 identity(1.0f);
    const glm::vec4 noFade(0.0f);

    constexpr float cfTileScale       = 1.45f;
    GuiImageData *tileData            = nullptr;
    GuiImageData *tileSelectedData    = nullptr;
    GuiImageData *tileSelectedOverlay = nullptr;

    void drawQuad(GuiImageData *data, const glm::mat4 &view, const glm::vec4 &color) {
        if (data == nullptr || data->getTexture() == nullptr) {
            return;
        }
        Shader3D::instance()->setShaders();
        Shader3D::instance()->setProjectionMtx(identity);
        Shader3D::instance()->setViewMtx(identity);
        Shader3D::instance()->setTextureAndSampler(data->getTexture(), data->getSampler());
        Shader3D::instance()->setAlphaFadeOut(noFade);
        Shader3D::instance()->setDistanceFadeOut(0.0f);
        Shader3D::instance()->setModelViewMtx(view);
        Shader3D::instance()->setColorIntensity(color);
        Shader3D::instance()->setAttributeBuffer(); // default quad
        Shader3D::instance()->draw(GX2_PRIMITIVE_MODE_QUADS, 4);
    }
} // namespace

GameIcon::GameIcon(GuiImageData *preloadImage) : GuiImage(preloadImage) {
    // The menu creates icons only on its render thread.
    if (tileData == nullptr) {
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, cfGameIconPosVtxs, sizeof(cfGameIconPosVtxs));
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, cfGameIconTexCoords, sizeof(cfGameIconTexCoords));
        tileData            = Resources::GetImageData("tile.png");
        tileSelectedData    = Resources::GetImageData("tileSelected.png");
        tileSelectedOverlay = Resources::GetImageData("tileSelectedOverlay.png");
    }
}

void GameIcon::draw(CVideo *pVideo) {
    if (!isVisible() || !imageData || !imageData->getTexture()) {
        return;
    }
    float currPosX   = getCenterX() * pVideo->getWidthScaleFactor() * 2.0f;
    float currPosY   = getCenterY() * pVideo->getHeightScaleFactor() * 2.0f;
    float currPosZ   = getDepth() * pVideo->getDepthScaleFactor() * 2.0f;
    float currScaleX = getScaleX() * (float) getWidth() * pVideo->getWidthScaleFactor();
    float currScaleY = getScaleY() * (float) getHeight() * pVideo->getHeightScaleFactor();
    float currScaleZ = getScaleZ() * (float) getWidth() * pVideo->getDepthScaleFactor();

    glm::mat4 iconView = glm::translate(identity, glm::vec3(currPosX, currPosY, currPosZ));
    glm::mat4 tileView = glm::scale(iconView, glm::vec3(currScaleX * cfTileScale, currScaleY * cfTileScale, 1.0f));
    iconView           = glm::scale(iconView, glm::vec3(currScaleX, currScaleY, currScaleZ));

    glm::vec4 tileColor(1.0f, 1.0f, 1.0f, getAlpha());

    //! 1. the glass tile behind the icon, without depth writes so it never hides an icon
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_DISABLE, GX2_COMPARE_FUNC_LEQUAL);
    drawQuad(selected ? tileSelectedData : tileData, tileView, tileColor);
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);

    //! 2. the icon
    Shader3D::instance()->setShaders();
    Shader3D::instance()->setProjectionMtx(identity);
    Shader3D::instance()->setViewMtx(identity);
    Shader3D::instance()->setTextureAndSampler(imageData->getTexture(), imageData->getSampler());
    Shader3D::instance()->setAlphaFadeOut(noFade);
    Shader3D::instance()->setDistanceFadeOut(0.0f);
    Shader3D::instance()->setModelViewMtx(iconView);
    Shader3D::instance()->setColorIntensity(tileColor);
    Shader3D::instance()->setAttributeBuffer(vertexCount, cfGameIconPosVtxs, cfGameIconTexCoords);
    Shader3D::instance()->draw(GX2_PRIMITIVE_MODE_QUADS, vertexCount);

    //! 3. selection: corner brackets and the "Start" band on top of the icon
    if (selected) {
        GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
        drawQuad(tileSelectedOverlay, tileView, tileColor);
        GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
    }
}
