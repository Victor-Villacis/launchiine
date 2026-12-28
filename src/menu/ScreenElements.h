#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace ScreenElements {
    template<class Texture>
    struct DialogImages {
        Texture *top, *middle, *bottom, *row, *back, *selection;
    };

    // GuiFrame and GuiButton borrow their children. Keep ownership separate
    // from the changing screen lists and release textures after all drawables.
    template<typename Element, typename Texture, typename Resources>
    class Children {
    public:
        template<typename Widget, typename... Args>
        Widget *make(Args &&...args) {
            auto widget = std::make_unique<Widget>(std::forward<Args>(args)...);
            auto *ptr   = widget.get();
            widgets.push_back(std::move(widget));
            return ptr;
        }

        Texture *texture(const char *name) {
            Reference data(Resources::GetImageData(name), &Resources::RemoveImageData);
            auto *ptr = data.get();
            textures.push_back(std::move(data));
            return ptr;
        }

        // Acquire the six common panel textures lazily once per theme
        // session. Per-dialog thumbnails and previews remain short lived.
        const DialogImages<Texture> &dialogImages() {
            if (!panel) {
                panel = DialogImages<Texture>{texture("dialogTop.png"), texture("dialogMid.png"), texture("dialogBottom.png"),
                                              texture("dialogRow.png"), texture("dialogBack.png"), texture("dialogSelect.png")};
            }
            return *panel;
        }

    private:
        std::optional<DialogImages<Texture>> panel;
        using Reference = std::unique_ptr<Texture, decltype(&Resources::RemoveImageData)>;
        std::vector<Reference> textures;
        std::vector<std::unique_ptr<Element>> widgets;
    };

    // Move the actual grid and details widgets. The views keep the same
    // logical dimensions on both displays, including while scrolling.
    // Leave the user badge, corner controls and dialog layers in place.
    template<typename Element>
    bool swapViews(std::vector<Element *> &pad, std::vector<Element *> &tv, Element *fromPad, Element *fromTv) {
        if (!fromPad || !fromTv || fromPad == fromTv) return false;
        auto a = std::find(pad.begin(), pad.end(), fromPad);
        auto b = std::find(tv.begin(), tv.end(), fromTv);
        if (a == pad.end() || b == tv.end()) return false;
        std::iter_swap(a, b);
        return true;
    }

    // The same dialog can be on both screens. Advance it once, GamePad first.
    // Callbacks can resize the lists. Keep indices, recheck live bounds and
    // leave newly appended rows for the next pass without allocating per frame.
    template<typename Element, typename Visit>
    void forEach(const std::vector<Element *> &pad, const std::vector<Element *> &tv, Visit visit) {
        const auto padCount = pad.size();
        const auto tvCount  = tv.size();
        for (size_t i = 0; i < padCount && i < pad.size(); ++i) {
            visit(pad[i]);
        }
        for (size_t i = 0; i < tvCount && i < tv.size(); ++i) {
            auto *element = tv[i];
            if (std::find(pad.begin(), pad.end(), element) == pad.end()) {
                visit(element);
            }
        }
    }
} // namespace ScreenElements
