#pragma once
#include "resources/Resources.h"
#include "system/Controllers.h"
#include <gui/GuiImage.h>
#include <gui/GuiText.h>
#include <memory>
#include <string>

class SearchBar {
public:
    void draw(CVideo *video, const std::string &filter, int position, size_t total, const std::string &notice, int channel, bool remote);

private:
    struct Panel {
        explicit Panel(const char *name);
        void draw(CVideo *video, int y);
        std::unique_ptr<GuiImageData, decltype(&Resources::RemoveImageData)> data;
        std::unique_ptr<GuiImage> image;
    };
    struct Content {
        Content();
        Panel strip{"searchStrip.png"};
        std::unique_ptr<Panel> empty;
        GuiText query, count, edit, refine, clear, headline, guidance;
        std::string shown, message;
        int selected = -2;
        size_t hits  = 0;
        Controllers::Labels labels{};
        bool pointer = false;
    };
    std::unique_ptr<Content> content;
};
