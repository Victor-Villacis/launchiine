#include "game/Folders.h"
#include "menu/DialogInput.h"
#include "menu/MenuActions.h"
#include "menu/ScreenElements.h"
#include <cassert>
#include <cstdio>
#include <memory>

// The picker needs only the theme IDs, names and save result. No GUI or
// filesystem is linked into this command-navigation test.
namespace glm {
    struct vec4;
}
#include "menu/ThemeMenu.h"

namespace Theme {
    static Id active, saved;
    static bool writable;
    static int writes;
    static Typeface chosen;
    Typeface typeface() { return Typeface::Automatic; }
    bool saveTypeface(Typeface face) { chosen = face; ++writes; return writable; }
    const char *typefaceName(Typeface face) {
        const char *names[] = {"Automatic", "Classic", "Atkinson Hyperlegible"};
        return names[static_cast<int>(face)];
    }
    Id current() { return active; }
    const char *name(Id id) {
        const char *names[] = {"Light", "Dark", "Midnight", "Retro 90s"};
        return names[static_cast<int>(id)];
    }
    bool save(Id id) {
        ++writes;
        saved = id;
        return writable;
    }
} // namespace Theme

static void testThemePicker() {
    const char *keys[] = {"light", "dark", "midnight", "retro90s"};
    for (int active = 0; active < 4; ++active) {
        Theme::active = static_cast<Theme::Id>(active);
        Theme::writes = 0;
        int selection = -1, restarts = 0, exits = 0;
        MenuActions dialog;
        std::string title;
        // Destroy the presenter before dispatch, as MainWindow does.
        auto open = [&] {
            ThemeMenu picker([&](const std::string &heading, MenuActions menu, int32_t row) {
                title = heading;
                dialog = std::move(menu);
                selection = row; }, [&] { ++exits; }, [&] { ++restarts; });
            picker.open();
        };
        auto close = [&] {
            auto back = std::move(dialog.back);
            dialog    = {};
            assert(back);
            back();
        };
        open();
        assert(title == "Themes" && selection == active && dialog.illustration.empty());
        for (int i = 0; i < 4; ++i) {
            const std::string file = std::string(keys[i]) + ".png";
            assert(dialog.size() == 5 && dialog.thumbnail(i) == "thumb_" + file);
            assert((dialog.label(i).find("Active") != std::string::npos) == (i == active));
            dialog.take(i)();
            assert(dialog.illustration == "preview_" + file);
            assert(title.find(Theme::name(static_cast<Theme::Id>(i))) == 0);
            assert(selection == 0 && dialog.size() == size_t((i >= 2) + (i != active)));
            if (i >= 2) {
                assert(dialog.label(0) == "Preview game details");
                dialog.take(0)();
                assert(dialog.illustration == "detail_" + file && dialog.label(0) == "Preview game grid");
                dialog.take(0)();
                assert(dialog.illustration == "preview_" + file);
            }
            close();
            assert(title == "Themes" && selection == i);
        }
        close();
        assert(exits == 1 && !Theme::writes && !restarts);

        const int target = (active + 1) % 4;
        open();
        dialog.take(target)();
        if (target >= 2) dialog.take(0)(); // apply from the detail view
        auto illustration = dialog.illustration;
        const int apply   = target >= 2 ? 1 : 0;
        assert(dialog.label(apply) == "Apply and restart menu");
        Theme::writable = false;
        dialog.take(apply)();
        assert(Theme::writes == 1 && !restarts && title == "Could not save the theme");
        close();
        assert(dialog.illustration == illustration && dialog.label(apply) == "Apply and restart menu");
        Theme::writable = true;
        dialog.take(apply)();
        assert(Theme::writes == 2 && Theme::saved == static_cast<Theme::Id>(target));
        assert(restarts == 1 && !dialog.take(apply));

        open();
        assert(dialog.size() == 5 && dialog.label(4).find("Typeface") == 0);
        dialog.take(4)();
        assert(title == "Typeface" && selection == 0 && dialog.size() == 3);
        dialog.take(0)();
        assert(dialog.size() == 1);
        close();
        dialog.take(2)();
        assert(selection == 1 && dialog.label(selection) == "Cancel");
        dialog.take(selection)();
        close();
        assert(title == "Themes" && selection == 4 && Theme::writes == 2 && restarts == 1);
        dialog.take(4)();
        dialog.take(2)();
        Theme::writable = false;
        dialog.take(0)();
        assert(title == "Could not save the typeface" && restarts == 1);
        close();
        Theme::writable = true;
        dialog.take(0)();
        assert(Theme::chosen == Theme::Typeface::Atkinson && Theme::writes == 4 && restarts == 2);
    }
}

namespace {
    struct Widget {
        virtual ~Widget() = default;
    };
    struct TestTexture {
        int refs  = 0;
        int users = 0;
    } shared;
    struct TestResources {
        static TestTexture *GetImageData(const char *key) {
            if (!key) return nullptr;
            ++shared.refs;
            return &shared;
        }
        static void RemoveImageData(TestTexture *texture) {
            assert(texture == &shared && !texture->users && texture->refs);
            --texture->refs;
        }
    };
    struct Badge : Widget {
        TestTexture *texture;
        explicit Badge(TestTexture *data) : texture(data) { ++texture->users; }
        ~Badge() override {
            assert(texture->refs > 0);
            --texture->users;
        }
    };
} // namespace

static void testWidgetOwnership() {
    for (int frame = 0; frame <= 1000; ++frame) {
        assert(!shared.refs && !shared.users);
        ScreenElements::Children<Widget, TestTexture, TestResources> children;
        assert(!children.texture(nullptr));
        if (!frame) {
            assert(!shared.refs);
            const auto &panel = children.dialogImages();
            for (int i = 0; i < 1000; ++i) {
                assert(&children.dialogImages() == &panel && panel.top == &shared && panel.selection == &shared);
                assert(shared.refs == 6);
            }
            continue;
        }
        auto *data = children.texture("badge");
        auto *pad  = children.make<Badge>(data);
        // Reallocation must never invalidate a frame's borrowed pointer.
        for (int i = 0; i < 16; ++i) children.make<Widget>();
        auto *tv = children.make<Badge>(data);
        assert(children.texture("badge") == data);
        assert(pad != tv && pad->texture == tv->texture && shared.refs == 2 && shared.users == 2);
    }
    assert(!shared.refs && !shared.users);
}

static void testSharedScreens() {
    // Swap during navigation without rebuilding the page or displacing
    // overlays. A detached or stale destination must leave both lists intact.
    {
        int grid = 301, details = 1, badge = 2, modal = 3;
        std::vector<int *> pad{&grid, &badge, &modal}, tv{&details, &modal};
        for (int i = 0; i < 100; ++i) {
            assert(ScreenElements::swapViews(pad, tv, &grid, &details));
            assert(!ScreenElements::swapViews(pad, tv, &grid, &details));
            assert(pad.front() == &details && tv.front() == &grid && pad[1] == &badge);
            ++*tv.front();
            int updates = 0, overlays = 0;
            ScreenElements::forEach(pad, tv, [&](int *view) {
                updates += view == &grid;
                overlays += view == &modal;
            });
            assert(updates == 1 && overlays == 1);
            assert(ScreenElements::swapViews(pad, tv, &details, &grid));
            assert(pad.front() == &grid && *pad.front() == 302 + i && tv.front() == &details);
        }
    }
    int padOnly = 1, dialog = 2, tvOnly = 3, queued = 4;
    std::vector<int *> pad{&padOnly, &dialog};
    std::vector<int *> tv{&tvOnly, &dialog};
    std::vector<int> calls;
    ScreenElements::forEach(pad, tv, [&](int *element) {
        calls.push_back(*element);
        if (element == &padOnly) {
            pad.push_back(&queued);
            tv.push_back(&queued);
        }
    });
    assert(calls == std::vector<int>({1, 2, 3}));
    calls.clear();
    ScreenElements::forEach(pad, tv, [&](int *element) {
        calls.push_back(*element);
        if (element == &tvOnly) tv.clear();
    });
    assert(calls == std::vector<int>({1, 2, 4, 3}));
}

static void testLongMenus() {
    for (int size : {1, 6, 7, 8, 9, 15, 301, 700}) {
        int picked    = -1;
        int selection = size - 1;
        int backs     = 0;
        MenuActions view, all;
        all.detail = "Game";
        all.hint   = "Version";
        all.back   = [&] { ++backs; };
        for (int id = 0; id < size; ++id) {
            all.add("Duplicate", [&, id] { picked = id; });
        }
        MenuActions::Reopen show = [&](MenuActions actions, int32_t row) {
            view      = std::move(actions).page(row, show);
            selection = row;
            assert(view.detail == "Game" && view.hint == "Version");
            assert(view.labels().size() <= 6 && selection >= 0 && (size_t) selection < view.labels().size());
        };
        show(all, selection);
        assert(view.illustration.empty());
        for (size_t i = 0; i < view.size(); ++i) assert(view.thumbnail(i).empty());
        view.back();
        assert(backs == 1);
        view.take(selection)();
        assert(picked == size - 1);
        show(all, 0);
        if (size > 6) {
            view.take(4)();                        // next
            view.take(view.labels().size() - 1)(); // previous
            view.take(0)();
            assert(picked == 0);
            show(all, 0);
            for (int i = 4; i < size; i += 4) {
                assert(view.labels()[4].find("Next") == 0);
                view.take(4)();
            }
            view.take((size - 1) % 4)();
            assert(picked == size - 1);
        }
    }
}

static void testDialogInput() {
    using DialogInput::Action;
    struct Keys {
        enum {
            CHANNEL_1 = 1,
            BUTTON_A = 1, BUTTON_B = 2, BUTTON_UP = 4, BUTTON_DOWN = 8,
            BUTTON_LEFT = 16, BUTTON_RIGHT = 32, STICK_L_UP = 64, STICK_L_DOWN = 128,
            STICK_L_LEFT = 256, STICK_L_RIGHT = 512,
        };
    };
    struct Pad {
        int chan = Keys::CHANNEL_1;
        struct {
            unsigned buttons_d = 0;
            bool touched = false, validPointer = false;
        } data, lastData;
    } pad, remote;
    remote.chan = 2;
    DialogInput::Gate gate;
    const auto edge = [&](Pad &p, unsigned buttons) {
        p.data.buttons_d = buttons;
        return gate.take<Keys>(p);
    };

    // An account picker or launch prompt may open between two controller
    // reads. Never let another controller accept an unseen default.
    assert(edge(remote, Keys::BUTTON_A) == Action::None);
    gate.presented();
    assert(edge(pad, 0) == Action::None);
    assert(edge(remote, Keys::BUTTON_RIGHT) == Action::Right);
    assert(edge(pad, Keys::BUTTON_A) == Action::None);
    gate.presented();
    assert(edge(pad, Keys::BUTTON_A) == Action::Confirm);
    assert(edge(remote, Keys::BUTTON_B) == Action::None);
    gate.presented();
    assert(edge(remote, Keys::BUTTON_B) == Action::Cancel);

    const Action single[] = {Action::Confirm, Action::Cancel, Action::Up, Action::Down, Action::Left,
                             Action::Right, Action::Up, Action::Down, Action::Left, Action::Right};
    for (unsigned i = 0; i < 10; ++i) {
        for (unsigned j = 0; j < 10; ++j) {
            gate.presented();
            assert(edge(pad, (1u << i) | (1u << j)) == (i == j ? single[i] : Action::None));
        }
    }
    // A release and reacquisition over a different row must not acknowledge
    // a highlighted command when IR tracking disappears on the press.
    remote.lastData.validPointer = true;
    gate.presented();
    assert(edge(remote, Keys::BUTTON_A) == Action::None);
    remote.data.validPointer = true;
    gate.presented();
    assert(edge(remote, Keys::BUTTON_A) == Action::Point);
    gate.presented();
    assert(edge(remote, Keys::BUTTON_B) == Action::Cancel);

    // Held contact, bad calibration or a simultaneous button cannot tap a
    // row in the newly opened menu. A fresh valid touch is still accepted.
    pad.data.touched = true;
    gate.presented();
    assert(edge(pad, 0) == Action::None);
    pad.data.validPointer = pad.lastData.touched = true;
    gate.presented();
    assert(edge(pad, 0) == Action::None);
    assert(edge(pad, Keys::BUTTON_A) == Action::None);
    pad.lastData.touched = false;
    gate.presented();
    assert(edge(pad, Keys::BUTTON_B) == Action::None);
    gate.presented();
    assert(edge(pad, 0) == Action::Point);
    assert(edge(remote, Keys::BUTTON_A) == Action::None);
}

int main() {
    testDialogInput();
    testThemePicker();
    testLongMenus();
    testWidgetOwnership();
    testSharedScreens();
    MenuActions dialog;
    uint64_t moved = 0;
    for (bool insideFolder : {false, true}) {
        if (insideFolder) {
            dialog.add("Main grid", [&] { moved = 0; });
        }
        // The visible row order can vary and user folder names need not be unique.
        for (uint64_t i : {1, 2}) {
            const auto id = Folders::USER_FOLDER_BASE + i;
            dialog.add("Favorites", [&, id] { moved = id; });
        }
        auto labels = dialog.labels();
        assert(labels.size() == (insideFolder ? 3 : 2) && labels.back() == "Favorites");
        moved       = 0;
        auto select = dialog.take(insideFolder ? 2 : 1);
        assert(select && !dialog.take(0));
        select();
        assert(moved == Folders::USER_FOLDER_BASE + 2);
    }

    // A choice can synchronously open a second dialog. An invalid choice,
    // Cancel or closing the menu releases all remaining captures.
    bool deleted = false;
    auto confirm = [&] {
        dialog.add("Delete", [&] { deleted = true; });
        dialog.add("Cancel", {});
    };
    dialog.add("Delete folder", confirm);
    dialog.take(0)();
    assert(dialog.labels().size() == 2);
    assert(!dialog.take(1) && !dialog.take(0) && !deleted);
    for (auto bad : {-1, 2, 100}) {
        confirm();
        assert(!dialog.take(bad) && dialog.labels().empty() && !deleted);
    }
    auto capture = std::make_shared<int>(0);
    dialog.add("Release", [capture] { ++*capture; });
    dialog = {};
    assert(capture.use_count() == 1 && *capture == 0);
    confirm();
    dialog.take(0)();
    assert(deleted);

    assert(Folders::cleanName("").empty());
    assert(Folders::cleanName(" \t\n\r ").empty());
    assert(Folders::cleanName(" \tPokémon\nWii U  ") == "Pokémon Wii U");
    assert(Folders::cleanName("Two  spaces") == "Two  spaces");
    puts("Menu actions PASS (themes, previews, saving, optional rows, duplicate labels, nested dialogs and cancellation)");
}
