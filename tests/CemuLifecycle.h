#pragma once

#include "gui/PlazaView.h"
#include <sysapp/switch.h>

// A disposable Cemu profile only. EManual queues Cemu's simulated foreground
// transition. Never issue a confirm button, launch a title or write a save.
class CemuStress : private GuiController {
    static constexpr uint64_t FIRST = 0x00050000FA000001ULL;
    // The window owns this invisible widget on both displays. Count actual
    // draws before and during identity checks, including a stopped handoff.
    struct DrawProbe final : GuiFrame {
        DrawProbe() : GuiFrame(1, 1) {}
        void draw(CVideo *) override { ++draws; }
        unsigned draws = 0;
    };
    DrawProbe *probe = nullptr;
    unsigned frame = 0, returns = 0, changes = 0, waiting = 0;
    uint64_t selected = 0;
    bool done = false, dialog = false;
    bool update(int32_t, int32_t) override { return true; }

    void check(bool ok, const char *reason) {
        if (ok || done) return;
        DEBUG_FUNCTION_LINE("Lifecycle FAIL frame=%u reason=%s", frame, reason);
        done = true;
    }

    void measure(MainWindow &window, const char *phase, unsigned expected) {
        const auto gaps = window.frameIntervals.snapshot();
        const auto work = window.frameMetrics.snapshot();
        check(gaps.count == expected && gaps.elapsedUs && work.count == expected, "frame count");
        DEBUG_FUNCTION_LINE("Lifecycle phase=%s intervals=%u fps_x10=%u p95_us=%u peak_us=%u slow=%u work_p95_us=%u work_peak_us=%u", phase, gaps.count,
                            gaps.fpsTenths(), gaps.p95Us, gaps.peakUs, gaps.slow, work.p95Us, work.peakUs);
        window.frameIntervals.reset();
        window.frameMetrics.reset();
    }

    void press(MainWindow &window, uint32_t key) {
        lastData       = data;
        data           = {};
        data.buttons_h = data.buttons_d = key;
        data.buttons_r                  = lastData.buttons_h;
        if (!window.isInputBlocked()) window.update(this);
    }

public:
    CemuStress() : GuiController(GuiTrigger::CHANNEL_1) {}
    bool finished() const { return done; }

    void step(MainWindow &window) {
        auto &grid = *window.libraryGrid;
        if (!frame) {
            if (!window.gridInteractive() || !window.gameList.readyTitleCount() || static_cast<size_t>(window.gameList.size()) != window.gameList.readyTitleCount()) return;
            const auto count = window.gameList.size();
            check(OSGetTitleID() == 0x00050000FB000001ULL && count >= 30 && count <= 1000 &&
                          grid.getSelectedGame() == FIRST + count - 1,
                  "fixture");
            if (done) return;
            DEBUG_FUNCTION_LINE("Cemu lifecycle build, titles=%u", (unsigned) count);
        }
        if (waiting) {
            if (!window.isInputBlocked()) {
                check(++waiting < 90, "foreground not released");
                return;
            }
            check(!window.frameIntervals.snapshot().count && !window.frameMetrics.snapshot().count, "stale timing");
            check(grid.getSelectedGame() == selected && (window.listMenu != nullptr) == dialog, "restore");
            // A buffered Back would dismiss the restored menu if it leaked.
            press(window, GuiTrigger::BUTTON_B);
            check((window.listMenu != nullptr) == dialog, "input leaked on resume");
            if (returns == 2) {
                const auto &page = window.menuActions.shelf;
                check(page && !page->drawn && !page->pointer.confirm(2, selected, 0), "stale pointer after release");
                if (done) return;
                page->pointer.clear();
            }
            waiting = 0;
            ++returns;
            DEBUG_FUNCTION_LINE("Lifecycle restored=%u dialog=%u", returns, (unsigned) dialog);
        }
        const unsigned slot = frame++;
        if (slot == 30) {
            window.frameIntervals.reset();
            window.frameMetrics.reset();
        }
        if (slot == 90) {
            measure(window, "idle", 60);
            // Start inside a full row even if the last page is a singleton.
            window.jumpToId(FIRST + 1);
        }
        if (slot >= 90 && slot < 150 && (slot % 5) == 0) {
            const auto before = grid.getSelectedGame();
            press(window, slot % 10 ? GuiTrigger::BUTTON_RIGHT : GuiTrigger::BUTTON_LEFT);
            if (grid.getSelectedGame() != before) ++changes;
        } else if (slot >= 150 && slot < 230) {
            if (slot == 150) {
                measure(window, "navigation", 60);
                check(changes == 12 && grid.getSelectedGame() == FIRST + 1, "D-pad selection");
                window.jumpToId(FIRST + window.gameList.size() - 1);
            }
            const auto offset = (slot - 150) % 20;
            if (offset == 0) {
                press(window, (slot - 150) % 40 ? GuiTrigger::BUTTON_ZL : GuiTrigger::BUTTON_ZR);
                check(window.listMenu, "open menu");
            } else if (offset == 4) {
                press(window, GuiTrigger::BUTTON_B);
                check(!window.dialogActive(), "dismiss menu");
            } else
                press(window, 0);
        } else if (slot == 230 || slot == 260) {
            if (slot == 230) measure(window, "dialogs", 80);
            dialog = slot == 260;
            if (dialog) press(window, GuiTrigger::BUTTON_ZR);
            selected = grid.getSelectedGame();
            check(!window.isInputBlocked() && (window.listMenu != nullptr) == dialog, "before release");
            if (done) return;
            waiting = 1;
            SYSSwitchToEManual();
        } else if (slot == 280) {
            press(window, GuiTrigger::BUTTON_B);
            check(!window.dialogActive(), "dismiss after restore");
        } else if (slot == 300) {
            check(window.gridInteractive() && !window.dialogActive() && returns == 2 && grid.getSelectedGame() == selected, "grid resumed");
            if (done) return;
            // Exercise refusal before handoff. No fake game is runnable.
            window.dispatch({selected, {}, TitleLauncher::Route::Missing});
            check(window.isInputBlocked() && !window.launchInProgress, "launch refusal");
        } else if (slot == 320) {
            check(window.listMenu && !window.isInputBlocked() && window.menuActions.label(0) == "Retry", "retry after refusal");
            press(window, GuiTrigger::BUTTON_B);
            check(!window.dialogActive(), "cancel after refusal");
        } else if (slot == 340) {
            check(window.gridInteractive() && grid.getSelectedGame() == selected, "grid after refusal");
            window.jumpToId(FIRST + 4);
        } else if (slot > 340 && slot < 400) {
            const unsigned row   = (slot - 340) / 20;
            const unsigned phase = (slot - 340) % 20;
            const auto rightmost = FIRST + 4 + 5 * row;
            if (!phase) window.jumpToId(rightmost);
            if (phase == 6) {
                press(window, GuiTrigger::BUTTON_RIGHT);
                check(grid.getSelectedGame() == rightmost + 11, "right edge");
            } else if (phase == 14) {
                press(window, GuiTrigger::BUTTON_LEFT);
                check(grid.getSelectedGame() == rightmost, "left edge");
            } else
                press(window, 0);
        } else if (slot >= 400 && slot < 490) {
            const auto saved = QuickSettings::get().plaza;
            if (slot == 400) window.jumpToId(selected);
            const auto phase = (slot - 400) % 30;
            if (phase == 4) {
                press(window, GuiTrigger::STICK_R_RIGHT);
            } else if (phase == 29) {
                const auto mode  = window.views.current(saved, QuickSettings::personal());
                const auto *view = window.plaza.get();
                check(view && !view->unavailable(mode) && view->behindGrid() == Plaza::background(mode) &&
                              view->gallery() == (mode == Plaza::Mode::Gallery) &&
                              view->onCompanion() == (Plaza::companion(mode) || mode == Plaza::Mode::Gallery),
                      "view activation");
                check((mode == saved) == (slot == 489) && grid.getSelectedGame() == selected, "view cycle");
            } else
                press(window, 0);
        } else if (slot == 490) {
            press(window, GuiTrigger::STICK_R_UP);
            check(window.listMenu, "view chooser");
        } else if (slot == 495) {
            check(window.listMenu && window.menuActions.size() == 6 && window.menuActions.label(5).find("Plaza setup") == 0, "residents location");
            if (done) return;
            window.OnListMenuChosen(window.listMenu, 5);
            const auto cast = QuickSettings::get().residents;
            check(window.listMenu && window.menuActions.size() == 5 && window.menuActions.label(int(cast)).find("Saved") == 0, "current residents");
        } else if (slot == 515) {
            check(window.listMenu && window.menuActions.label(4).find("Scene") == 0, "scene location");
            if (done) return;
            window.OnListMenuChosen(window.listMenu, 4);
            const auto scene = QuickSettings::get().world;
            check(window.listMenu && window.menuActions.size() == 5 && window.menuActions.label(int(scene)).find("Saved") == 0, "current scene");
        } else if (slot == 535) {
            press(window, GuiTrigger::BUTTON_B);
            check(window.listMenu && window.menuActions.size() == 5, "back from scene");
        } else if (slot == 555) {
            press(window, GuiTrigger::BUTTON_B);
            check(window.listMenu && window.menuActions.size() == 6, "back from residents");
        } else if (slot == 575) {
            press(window, GuiTrigger::BUTTON_B);
            check(!window.dialogActive(), "close view chooser");
        } else if (slot == 595) {
            check(window.gridInteractive() && grid.getSelectedGame() == selected, "selection after views");
            if (done) return;
            DEBUG_FUNCTION_LINE("Lifecycle edges=3 views=3 chooser=1 residents=1 scenes=1");
            press(window, GuiTrigger::BUTTON_X);
            check(window.isInputBlocked(), "screen swap did not isolate input");
        } else if (slot == 600) {
            MenuActions menu;
            menu.shelf=std::make_shared<Shelf::Page>(1,0,nullptr);
            menu.shelf->add(Shelf::Kind::Installed,"Fixture","Console","U",0x08759a,selected);
            menu.add("Fixture",[this] { check(false, "accidental launch after restore"); });
            window.openListMenu("Foreground test",std::move(menu));
        } else if (slot == 607) {
            auto page=window.menuActions.shelf;
            check(page && page->drawn && !page->pointer.confirm(2,selected,0),"arm remote");
            if(done) return;
            page->pointer.observe(2,true,false);
            dialog=true;
            waiting=1;
            SYSSwitchToEManual();
        } else if (slot == 625) {
            check(returns == 3 && window.menuActions.shelf && window.menuActions.shelf->drawn,"resume shelf");
            if(done) return;
            press(window,GuiTrigger::BUTTON_B);
        } else if (slot == 645) {
            press(window,GuiTrigger::BUTTON_X);
            check(window.isInputBlocked() && grid.getSelectedGame()==selected,"swap back");
            probe = new DrawProbe;
            window.append(probe);
        } else if (slot == 650) {
            check(probe && probe->draws == 10, "draw probe missing before account check");
            // Substitute only the observed identity, never change the emulated user.
            check(window.sessionUser.active() && window.gridInteractive(), "before account guard");
            if (done) return;
            const auto before=window.sessionUser;
            window.openQuickMenu(false);
            window.verifyResumeIdentity(before);
            check(window.listMenu && window.menuActions.size()>2 && !window.hidesSession(),"same identity lost dialog");
            auto changed=before;
            changed.persistentId=before.persistentId==1 ? 2 : 1;
            window.verifyResumeIdentity(changed);
            check(window.listMenu && window.menuActions.size()==2 && window.menuActions.label(0)=="Retry user check" &&
                  window.menuActions.label(1)=="Original Wii U Menu" && window.sessionUser.persistentId==before.persistentId && !window.launchInProgress && window.hidesSession(),"changed identity");
        } else if(slot==670) {
            check(probe->draws == 10, "previous library visible during account check");
            window.verifyResumeIdentity({});
            check(window.listMenu && window.menuActions.size()==2 && window.menuActions.label(0)=="Retry user check" &&
                  !window.launchInProgress && window.hidesSession() && grid.getSelectedGame()==selected,"missing identity");
            if(done) return;
            // Same-process return after dispatch. Never call a real launch API.
            window.closeListMenu();
            check(window.hidesSession() && window.isInputBlocked(), "identity gap exposed grid");
            window.userCheckPending = false; // Test the stopped-session guard independently.
            window.launchInProgress = true;
            window.gameList.setPaused(true);
            window.stopTitleLoader();
            window.resumeVideo();
            check(window.handoffReturned && window.listMenu && window.menuActions.silent && window.menuActions.size()==2 &&
                    window.menuActions.label(0)=="Keep waiting" && window.menuActions.label(1)=="Restart menu" &&
                    !window.canStartAudio() && !window.acceptsGridInput() && window.hidesSession(), "late handoff return");
        } else if (slot == 690) {
            check(probe->draws == 10, "previous library visible after interrupted handoff");
            check(!window.isInputBlocked() && !window.acceptsGridInput(),"waiting menu accessible");
            press(window,GuiTrigger::BUTTON_B);
            check(window.launchInProgress && window.handoffReturned && window.listMenu && window.isInputBlocked() &&
                  window.menuActions.label(0)=="Keep waiting" && grid.getSelectedGame()==selected, "escape from stopped session");
            if(done) return;
            DEBUG_FUNCTION_LINE("Lifecycle guards swaps=2 pointer=1 identities=3 handoff=1");
            DEBUG_FUNCTION_LINE("Lifecycle PASS restores=%u moves=%u dialogs=5 refusals=1", returns, changes);
            done = true;
        } else
            press(window, 0);
    }
};
