#include "MainWindow.h"
#include "game/Sounds.h"
#include "gui/ShelfTargets.h"
#include <gui/GuiController.h>

void MainWindow::moveShelf(ShelfLayout::Move direction) {
    const auto &p     = *menuActions.shelf;
    const auto target = ShelfLayout::move(p.total, p.focus, direction);
    menuActions.shelf->pointer.clear();
    if (target == p.focus) return;
    if (target >= p.first() && target < p.end()) {
        // Controllers are sampled sequentially. The next player must see
        // the new cursor before being able to confirm the new selection.
        menuActions.shelf->drawn = false;
        menuActions.shelf->focus = target;
        Sounds::play(Sounds::Id::Select);
        return;
    }
    auto reopen = p.reopen;
    if (reopen) {
        Sounds::play(Sounds::Id::Page);
        closeListMenu();
        reopen(target);
    }
}

void MainWindow::updateShelf(GuiController *controller, bool newTouch) {
    using namespace ShelfTargets;
    using Move    = ShelfLayout::Move;
    const auto &p = *menuActions.shelf;
    if (!p.drawn) return;
    const auto &data    = controller->data;
    const auto edge     = data.buttons_d;
    const bool wireless = !(controller->chan & GuiTrigger::CHANNEL_1);
    auto &pointer       = menuActions.shelf->pointer;
    if (wireless) pointer.observe(controller->chanIdx, data.validPointer && controller->lastData.validPointer, data.buttons_h & GuiTrigger::BUTTON_A);
    Target target{Hit::None};
    if (newTouch || (wireless && edge == GuiTrigger::BUTTON_A && data.validPointer)) {
        if (newTouch) pointer.clear();
        if (newTouch && edge) return;
        target = at(p.tiles.size(), data.x, data.y);
        if (target.hit != Hit::Tile) pointer.clear();
        else if (const uint64_t id = p.tiles[target.index].liveId) {
            const bool confirmed = !wireless || pointer.confirm(controller->chanIdx, id, target.index);
            if (target.index != p.local() || !confirmed) {
                menuActions.shelf->focus = p.first() + target.index;
                menuActions.shelf->drawn = false;
                return Sounds::play(Sounds::Id::Select);
            }
        }
    } else {
        switch (edge) {
            case GuiTrigger::BUTTON_B:
                target = {Hit::Back};
                break;
            case GuiTrigger::BUTTON_A:
                if (wireless && controller->lastData.validPointer) return;
                target = {Hit::Confirm};
                break;
            case GuiTrigger::BUTTON_UP:
            case GuiTrigger::STICK_L_UP:
                return moveShelf(Move::Up);
            case GuiTrigger::BUTTON_DOWN:
            case GuiTrigger::STICK_L_DOWN:
                return moveShelf(Move::Down);
            case GuiTrigger::BUTTON_LEFT:
            case GuiTrigger::STICK_L_LEFT:
                return moveShelf(Move::Left);
            case GuiTrigger::BUTTON_RIGHT:
            case GuiTrigger::STICK_L_RIGHT:
                return moveShelf(Move::Right);
            case GuiTrigger::BUTTON_L:
            case GuiTrigger::BUTTON_MINUS:
                return moveShelf(Move::PrevPage);
            case GuiTrigger::BUTTON_R:
            case GuiTrigger::BUTTON_PLUS:
                return moveShelf(Move::NextPage);
            default:
                return;
        }
    }
    switch (target.hit) {
        case Hit::None:
            return;
        case Hit::Previous:
            return moveShelf(Move::PrevPage);
        case Hit::Next:
            return moveShelf(Move::NextPage);
        case Hit::Back:
            Sounds::play(Sounds::Id::Back);
            return OnListMenuCancelled(listMenu);
        case Hit::Confirm:
            target.index = p.local();
            [[fallthrough]];
        case Hit::Tile:
            Sounds::play(Sounds::Id::Open);
            return OnListMenuChosen(listMenu, static_cast<int32_t>(target.index));
    }
}
