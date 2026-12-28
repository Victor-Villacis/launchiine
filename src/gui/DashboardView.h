#pragma once

#include "Dashboard.h"
#include "RawImage.h"
#include <gui/GuiImage.h>
#include <gui/GuiText.h>

class TitleCatalog;

namespace Dashboard {
    class View {
    public:
        View();
        ~View();
        void drawRows(CVideo *video, const Rows &rows, int selected);
        void drawHeading(CVideo *video, const std::string &name);
        void refreshCovers(const TitleCatalog *catalog, const std::vector<uint64_t> &ids, int page);
        void clearCovers();
        RawImage *cover(uint64_t id);
        void drawPoster(CVideo *video, RawImage *image, float x, float y, bool focused);

    private:
        struct Caption {
            Caption();
            GuiText label;
            GuiText count;
            GuiText prompt;
            std::string name;
            std::string countText;
            std::string promptText;
            int cursor = 0, total = 0;
        };
        struct Poster {
            uint64_t id = 0;
            std::string key;
            std::weak_ptr<const GameDb::Cover> source;
            RawImage *image = nullptr;
            void clear();
        };
        std::array<Caption, ROWS> captions;
        std::array<Poster, GamePicker::PER_PAGE> posters;
        GuiImage stripe, focus, border;
        GuiText heading;
        std::string headingText;
        GameDb::Cover scaled;
        uint32_t generation = 0;
        bool pending        = true;
    };
} // namespace Dashboard
