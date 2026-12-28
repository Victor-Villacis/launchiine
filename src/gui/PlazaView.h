#pragma once
#include "Plaza.h"
#include "ResidentCast.h"
#include <memory>
#include <string>

class CVideo;
class GuiIconGrid;
class GuiImageData;
class RawImage;
class TitleCatalog;

class PlazaView {
public:
    explicit PlazaView(GuiImageData *currentPortrait);
    ~PlazaView();
    void advance(Plaza::Mode mode, bool motion, bool paused, uint64_t id, int slot, const TitleCatalog &catalog, GuiIconGrid &grid, uint32_t uploads);
    bool unavailable(Plaza::Mode mode) const;
    bool residentsUnavailable(Plaza::Residents choice) const;
    const char *residentNotice(Plaza::Residents choice);
    bool behindGrid() const;
    bool onCompanion() const;
    bool gallery() const;
    void drawBackground(CVideo *video);
    void drawCompanion(CVideo *video, RawImage *cover, const std::string &name);

private:
    struct Art;
    std::unique_ptr<Art> art;
};
