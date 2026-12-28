#include "game/Folders.h"
#include "menu/MenuActions.h"
#include "menu/ScreenElements.h"
#include <cassert>
#include <cstdio>
#include <memory>

static void testSharedScreens() {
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

int main() {
    testLongMenus();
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
    puts("Menu actions PASS (optional rows, duplicate labels, nested dialogs, cancellation and names)");
}
