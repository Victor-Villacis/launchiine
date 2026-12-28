#pragma once

// This driver runs on the actual render thread, and is absent from men.rpx.
// All inputs are synthetic. There is deliberately no confirm or launch key.
#include "game/GameDb.h"
#include "menu/MainWindow.h"
#include "resources/Resources.h"
#include "utils/logger.h"
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <cstring>
#include <gui/GuiController.h>
#include <new>

#ifdef LAUNCHIINE_CEMU_USB
#include "CemuUsb.h"
#elif defined(LAUNCHIINE_CEMU_LIFECYCLE)
#include "CemuLifecycle.h"
#elif defined(LAUNCHIINE_CEMU_LIBRARY)
#include "CemuLibrary.h"
#else
class CemuStress : private GuiController {
    static constexpr uint64_t FIRST  = 0x00050000FA000001ULL;
    static constexpr unsigned COUNT  = 999;
    static constexpr unsigned WINDOW = 300;
    static constexpr unsigned ROUNDS = 10;
    unsigned frame = 0, rounds = 0, swaps = 0, dialogs = 0, queries = 0, jumps = 0;
    unsigned trace = 0, desktop = 0;
    FrameMetrics sorting;
    unsigned imageRefs = 0, soundRefs = 0;
    bool started = false, failed = false, initialTv = false;
    bool update(int32_t, int32_t) override { return true; }

    void check(bool ok, const char *condition) {
        if (ok || failed) return;
        failed = true;
        DEBUG_FUNCTION_LINE("Stress FAIL round=%u frame=%u trace=%u condition=%s", rounds, frame, trace, condition);
    }

    // Exercise the real search, layout, selection and D-pad handlers before
    // the measured rounds. Include partial pages and the old 300-icon edge.
    void probe(MainWindow &window) {
        auto &grid                        = *window.libraryGrid;
        static constexpr unsigned edges[] = {1, 15, 16, 299, 300, 301, 990, 999};
        const auto target                 = FIRST + edges[(trace / 8) % 8] - 1;
        lastData                          = data;
        data                              = {};
        switch (trace++ % 8) {
            case 0:
                window.jumpToId(target);
                check(grid.getSelectedGame() == target && grid.resultPosition() == (int) (target - FIRST), "boundary");
                break;
            case 1:
                window.applySearch("NoSuchTitle");
                check(!grid.resultCount() && !grid.getSelectedGame() && grid.resultPosition() == -1, "empty slot");
                break;
            case 2:
                window.applySearch("Fixture");
                check(grid.resultCount() == COUNT, "all matches");
                break;
            case 3: {
                const auto start = OSGetTime();
                grid.setResultOrder(SearchUi::Order::Alphabetical);
                sorting.record(OSTicksToMicroseconds(OSGetTime() - start));
                check(grid.getSelectedGame() == FIRST && grid.resultPosition() == 0, "alphabetical");
                break;
            }
            case 4:
                data.buttons_h = data.buttons_d = GuiTrigger::BUTTON_RIGHT;
                window.update(this);
                check(grid.getSelectedGame() == FIRST + 1 && grid.resultPosition() == 1, "D-pad");
                break;
            case 5:
                data.buttons_r = lastData.buttons_h;
                window.update(this);
                window.applySearch("Fixture 999");
                check(grid.resultCount() == 1 && grid.resultPosition() == 0 && grid.getSelectedGame() == FIRST + COUNT - 1, "narrow");
                break;
            case 6:
                window.applySearch("NoSuchTitle");
                break;
            default:
                window.applySearch("");
                check(grid.resultCount() == COUNT && grid.getSelectedGame() == target && grid.resultPosition() == (int) (target - FIRST), "restore after empty");
                break;
        }
        if (trace == 192 && !failed) {
            // Dense matches above have equal rank. A mixed-rank query must
            // actually change order, even if the entire result fits two pages.
            window.applySearch("99");
            check(grid.resultCount() == 19 && grid.getSelectedGame() == FIRST + 989, "word beats substring");
            grid.setResultOrder(SearchUi::Order::Alphabetical);
            check(grid.getSelectedGame() == FIRST + 98, "A-Z beats word rank");
            grid.setResultOrder(SearchUi::Order::Best);
            check(grid.getSelectedGame() == FIRST + 989, "rank restored");
            window.applySearch("NoSuchTitle");
            window.applySearch("");
            check(grid.getSelectedGame() == FIRST + COUNT - 1, "last restored");
            if (failed) return;
            auto stats = sorting.snapshot();
            DEBUG_FUNCTION_LINE("Stress trace steps=%u sorts=%u mean_us=%u p95_us=%u peak_us=%u", trace, stats.count, stats.meanUs, stats.p95Us, stats.peakUs);
        }
    }

    void measure(MainWindow &window) {
        auto stats      = window.frameMetrics.snapshot();
        auto art        = GameDb::metrics();
        unsigned images = 0, sounds = 0;
        auto *pool = Resources::instance;
        if (pool) {
            for (const auto &entry : pool->imageDataMap) images += entry.second.first;
            for (const auto &entry : pool->soundDataMap) sounds += entry.second.first;
        }
        DEBUG_FUNCTION_LINE("Stress round=%u frames=%u mean_us=%u peak_us=%u slow=%u images=%u sounds=%u disk=%u p95_us=%u p99_us=%u over=%u",
                            rounds, stats.count, stats.meanUs, stats.peakUs, stats.slow, images, sounds, art.diskHits, stats.p95Us, stats.p99Us, stats.overBudget);
        const auto gaps = window.frameIntervals.snapshot();
        DEBUG_FUNCTION_LINE("Stress cadence round=%u intervals=%u fps_x10=%u p95_us=%u p99_us=%u slow=%u", rounds, gaps.count, gaps.fpsTenths(), gaps.p95Us, gaps.p99Us, gaps.slow);
        if (rounds == 1) {
            imageRefs = images;
            soundRefs = sounds;
        }
        check(images && images == imageRefs && sounds == soundRefs, "resource counts");
        check(stats.count == WINDOW && !window.dialogActive() && !window.isInputBlocked(), "settled");
        check(window.gridOnTv == initialTv && window.libraryGrid->getSelectedGame() == FIRST + COUNT - 1, "restore");
    }

public:
    CemuStress() : GuiController(GuiTrigger::CHANNEL_1) {
        DEBUG_FUNCTION_LINE("Cemu stress build, synthetic input only");
    }

    void step(MainWindow &window) {
        if (failed || rounds == ROUNDS) return;
        auto &grid = *window.libraryGrid;
        if (!started) {
            if (window.gameList.readyTitleCount() != COUNT) return;
            check(OSGetTitleID() == 0x00050000FB000001ULL && window.gameList.size() == COUNT, "fixture");
            check(!window.dialogActive() && grid.getSelectedGame() == FIRST + COUNT - 1, "startup focus");
            if (failed) return;
            initialTv = window.gridOnTv;
            started   = true;
            DEBUG_FUNCTION_LINE("Stress begin");
        }
        // Render each new dialog on both screens and exercise the actual
        // direction dispatch. Never confirm or launch a fixture.
        if (desktop < 120) {
            lastData = data;
            data     = {};
            switch (desktop++) {
                case 0: {
                    auto recent = std::make_shared<const std::vector<uint64_t>>(std::vector<uint64_t>{FIRST, FIRST + 1, FIRST + 2});
                    window.openContinuePlaying(recent);
                    check(window.menuActions.detail.find("1 / 3") == 0, "carousel open");
                    break;
                }
                case 16:
                case 32:
                case 48: {
                    data.buttons_d = desktop == 17 ? GuiTrigger::BUTTON_RIGHT : desktop == 33 ? GuiTrigger::BUTTON_LEFT | GuiTrigger::BUTTON_RIGHT
                                                                                              : GuiTrigger::BUTTON_LEFT;
                    check(!window.isInputBlocked(), "carousel cooldown");
                    window.update(this);
                    check(window.menuActions.detail.find(desktop == 49 ? "1 / 3" : "2 / 3") == 0, "carousel movement");
                    break;
                }
                case 64:
                    window.openSystemDashboard();
                    check(window.menuActions.hint.find("GamePad") != std::string::npos, "system dashboard");
                    break;
                case 80:
                    window.openDiagnostics();
                    check(window.menuActions.label(2) == "Frame pacing and icons", "frame metrics");
                    break;
                case 96:
                    window.closeListMenu();
                    break;
                case 119:
                    check(!window.dialogActive() && !window.isInputBlocked(), "desktop dismiss");
                    DEBUG_FUNCTION_LINE("Stress desktop carousel and dashboard complete");
                    break;
            }
            return;
        }
        if (trace < 192) return probe(window);
        if (frame == WINDOW) {
            ++rounds;
            measure(window);
            if (failed) return;
            if (rounds == ROUNDS) {
                DEBUG_FUNCTION_LINE("Stress PASS swaps=%u dialogs=%u queries=%u jumps=%u", swaps, dialogs, queries, jumps);
                return;
            }
            frame = 0;
        }
        const unsigned slot = frame++;
        lastData            = data;
        data                = {};
        if (slot < 80 && slot % 2 == 0) {
            data.buttons_d = GuiTrigger::BUTTON_X;
        } else if (slot >= 80 && slot < 160) {
            if (slot % 20 == 0) data.buttons_d = slot % 40 == 0 ? GuiTrigger::BUTTON_ZR : GuiTrigger::BUTTON_ZL;
            if (slot % 20 == 3) data.buttons_d = GuiTrigger::BUTTON_B;
        } else if (slot >= 160 && slot < 240 && slot % 4 == 0) {
            const unsigned index = (slot - 160) / 4;
            const uint64_t id    = FIRST + ((19 - index) * 53 + rounds * 17) % COUNT;
            window.jumpToId(id);
            ++jumps;
            check(grid.getSelectedGame() == id, "jump");
        } else if (slot >= 240 && slot < 280 && slot % 5 == 0) {
            switch ((slot - 240) % 20) {
                case 0:
                    window.applySearch("Fixture 300");
                    check(grid.getSelectedGame() == FIRST + 299, "match");
                    break;
                case 5:
                    window.applySearch("NoSuchTitle");
                    check(!grid.getSelectedGame() && !grid.resultCount(), "empty");
                    break;
                case 10:
                    window.applySearch("Fixture 999");
                    check(grid.getSelectedGame() == FIRST + 998, "last");
                    break;
                default:
                    window.applySearch("");
                    check(grid.resultCount() == COUNT, "clear");
                    break;
            }
            ++queries;
        }
        data.buttons_h     = data.buttons_d;
        data.buttons_r     = lastData.buttons_h;
        bool before        = window.gridOnTv;
        auto selected      = grid.getSelectedGame();
        const bool opening = data.buttons_d == GuiTrigger::BUTTON_ZR || data.buttons_d == GuiTrigger::BUTTON_ZL;
        const auto start   = opening ? OSGetTime() : 0;
        if (!window.isInputBlocked()) window.update(this);
        if (opening) DEBUG_FUNCTION_LINE("Stress dialog %u open_us=%lld", dialogs + 1, OSTicksToMicroseconds(OSGetTime() - start));
        if (data.buttons_d == GuiTrigger::BUTTON_X) {
            ++swaps;
            check(window.gridOnTv != before && window.isInputBlocked() && grid.getSelectedGame() == selected, "swap");
        } else if (data.buttons_d == GuiTrigger::BUTTON_B) {
            check(!window.listMenu, "dismiss");
        } else if (data.buttons_d) {
            ++dialogs;
            check(window.listMenu, "open");
        }
    }
};
#endif
