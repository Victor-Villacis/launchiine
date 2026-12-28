#include "SearchBar.h"
#include "SearchUi.h"
#include "game/Theme.h"
#include <gx2/registers.h>

SearchBar::Panel::Panel(const char *name) : data(Resources::GetImageData(name), &Resources::RemoveImageData) {
    if (data && data->getTexture()) {
        image = std::make_unique<GuiImage>(data.get());
        image->setAlignment(ALIGN_CENTERED);
    }
}

void SearchBar::Panel::draw(CVideo *video, int y) {
    if (!image) return;
    image->setPosition(0, y);
    image->draw(video);
}

SearchBar::Content::Content()
    : query("", 29, Theme::textStrong()), count("", 23, Theme::text()), edit("", 23, Theme::text()), refine("", 25, Theme::textStrong()),
      clear("", 23, Theme::textStrong()), headline("No results", 37, Theme::textStrong()), guidance("Try a shorter name or change the filter.", 23, Theme::text()) {
    auto place = [](GuiText &text, int x, int y, int width) {
        text.setAlignment(ALIGN_CENTERED);
        text.setPosition(x, y);
        text.setMaxWidth(width, GuiText::DOTTED);
    };
    place(edit, -447, SearchUi::Y, 53);
    place(query, -227, SearchUi::Y, 350);
    place(count, 21, SearchUi::Y, 112);
    place(refine, 229, SearchUi::Y, 140);
    place(clear, 448, SearchUi::Y, 134);
    place(headline, 50, 23, 420);
    place(guidance, 50, -24, 438);
}

void SearchBar::draw(CVideo *video, const std::string &filter, int position, size_t total, const std::string &notice, int channel, bool remote) {
    if (!content) content = std::make_unique<Content>();
    auto &v            = *content;
    const auto &device = Controllers::get(channel);
    if (v.shown != filter || v.message != notice) {
        v.shown   = filter;
        v.message = notice;
        v.query.setText((notice.empty() ? SearchUi::display(filter) : notice).c_str());
    }
    if (position != v.selected || total != v.hits) {
        v.selected = position;
        v.hits     = total;
        v.count.setText(total ? (std::to_string(position + 1) + " / " + std::to_string(total)).c_str() : "0 results");
    }
    if (v.labels != device.labels || v.pointer != remote) {
        using Controllers::Button;
        v.pointer = remote;
        v.labels  = device.labels;
        v.edit.setText(remote ? "Edit" : device.shortKey(Button::Plus));
        v.refine.setText(remote ? "Refine" : (std::string(device.shortKey(Button::ZR)) + "  Refine").c_str());
        v.clear.setText((std::string(std::char_traits<char>::length(device.key(Button::B)) > 6 ? device.shortKey(Button::B) : device.key(Button::B)) + " Clear").c_str());
    }
    GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
    v.strip.draw(video, SearchUi::Y);
    for (auto *t : {&v.edit, &v.query, &v.count, &v.refine, &v.clear}) t->draw(video);
    if (!total) {
        if (!v.empty) v.empty = std::make_unique<Panel>("searchEmpty.png");
        v.empty->draw(video, 0);
        v.headline.draw(video);
        v.guidance.draw(video);
    }
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
}
