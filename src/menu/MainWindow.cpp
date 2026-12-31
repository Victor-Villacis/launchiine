/****************************************************************************
 * Copyright (C) 2015 Dimok
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#include "MainWindow.h"
#include "game/TitleId.h"
#include "utils/logger.h"

#include "EmulatorBrowser.h"
#include "GameSplashScreen.h"
#include "LibraryBrowser.h"
#include "ProfileHandoff.h"
#include "ScreenElements.h"
#include "ThemeMenu.h"
#include "TvInfoFrame.h"
#include "fs/FSUtils.h"
#include "game/Folders.h"
#include "game/GameDb.h"
#include "game/Sounds.h"
#include "game/Theme.h"
#include "game/TitleLauncher.h"
#include "game/Updates.h"
#include "game/WiiDisplay.h"
#include "gui/GuiIconGrid.h"
#include "gui/GuiTitleBrowser.h"
#include "gui/InputFrame.h"
#include "gui/PlazaView.h"
#include "gui/WPadInput.h"
#include "resources/Resources.h"
#include "system/BootTrace.h"
#include "system/Controllers.h"
#include "system/MenuFallback.h"
#include "system/StartupHealth.h"
#include "utils/AsyncExecutor.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cinttypes>
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <cstdio>
#include <dirent.h>
#include <future>
#include <malloc.h>
#include <sys/stat.h>
#include <sysapp/launch.h>
#include <utility>

MainWindow::MainWindow(int32_t w, int32_t h, Accounts::Identity user)
    : width(w), height(h), sessionUser(user) {
    // Build controller textures and the first view before creating workers.
    initialTitle = loadLastTitle();
    if (QuickSettings::usesSharedStore()) sharedLaunchId = initialTitle;
    startupFocus.arm(initialTitle, !QuickSettings::get().pinnedSearch.empty());
    if (QuickSettings::get().ultraFast) gameList.deferIcons();
    gameList.titleListChanged.connect(this, &MainWindow::OnGameTitleListChanged);
    gameList.titleUpdated.connect(this, &MainWindow::OnGameTitleUpdated);
    gameList.observeTitles = Updates::observe;

    for (int32_t i = 0; i < 4; i++) {
        std::string filename = "player" + std::to_string(i + 1) + "_point.png";
        pointerImg[i]        = children.make<GuiImage>(children.texture(filename.c_str()));
        pointerImg[i]->setScale(1.5f);
        pointerValid[i] = false;
    }
    BootTrace::session().mark("pointers-ready");
    BootTrace::session().mark("view-init");
    SetupMainView();
    // Avoid account queries and portraits on the recovery path. The user
    // can still open a text-only picker explicitly with Minus.
    if (StartupHealth::session().recovering()) {
        openRecovery();
        BootTrace::session().mark("recovery-prompt");
    } else if (!sessionUser.active()) {
        openUserCheck(sessionUser.unselected);
    } else {
        BootTrace::session().mark("user-tile");
        setupUserButton();
        BootTrace::session().mark("check-startup-user");
        if (Accounts::shouldAskAtStart()) openAccountSelect(false);
    }
}

void MainWindow::firstFramePresented() {
    if (!StartupHealth::session().recovering()) startTitleLoader(initialTitle);
}

bool MainWindow::startUpdatesWhenReady() {
    if (StartupHealth::session().recovering() || !titleLoader.valid()) return true;
    // A launch request may still be cancelled. Retry on the next idle frame.
    if (launchInProgress) return false;
    BootTrace::session().mark("updates-start");
    Updates::start();
    return true;
}

void MainWindow::startTitleLoader(uint64_t last) {
    // A failed handoff can reopen recovery after the user already continued.
    if (titleLoader.valid() || launchInProgress) return;
    BootTrace::session().mark("library-start");
    titleLoader = std::async(std::launch::async, [this, last] { gameList.load(last); });
    BootTrace::session().mark("library-dispatched");
}

void MainWindow::openRecovery(const std::string &error) {
    auto menu = ProfileHandoff::recovery(
            StartupHealth::session().manual(), error,
            [this] { startTitleLoader(0); },
            [this] {
                const auto reason = requestOriginalMenu();
                if (!reason.empty()) openRecovery(reason);
            },
            [this, error] { openRecovery(error); });
    openListMenu("Launchiine recovery", std::move(menu));
}

void MainWindow::setupUserButton() {
    auto accounts   = Accounts::list(Accounts::Images::CurrentOnly);
    uint8_t current = sessionUser.slot;
    DEBUG_FUNCTION_LINE("%d accounts, current slot %u", (int) accounts.size(), current);
    const Accounts::Account *account = nullptr;
    for (auto &a : accounts) {
        if (a.slot == current) {
            account = &a;
        }
    }
    if (account == nullptr) {
        return;
    }

    //! a framed tile with the Mii, like the user icon of the Wii U Menu
    auto *userFrameImage = children.make<GuiImage>(children.texture("userFrame.png"));
    userFrameImage->setScale(1.0f / 1.5f); // 1.5x texture for 1080p
    auto *userButton = children.make<GuiButton>(userFrameImage->getWidth() / 1.5f, userFrameImage->getHeight() / 1.5f);
    userButton->setImage(userFrameImage);
    if (!account->miiTga.empty()) {
        userMiiData = std::make_unique<GuiImageData>(account->miiTga.data(), account->miiTga.size(), GX2_TEX_CLAMP_MODE_MIRROR);
        if (userMiiData->getTexture()) {
            auto *userMiiImage = children.make<GuiImage>(userMiiData.get());
            userMiiImage->setScale(0.68f);
            userMiiImage->setAlignment(ALIGN_CENTER | ALIGN_MIDDLE);
            userButton->setIcon(userMiiImage);
        }
    }

    //! top left corner, like the Wii U Menu (top right: switch screens);
    //! the minus button opens the user picker as well (see update)
    userButton->setAlignment(ALIGN_LEFT | ALIGN_TOP);
    userButton->setPosition(16, -6);
    userButton->setTrigger(&userTouchTrigger);
    userButton->setTrigger(&userWpadTrigger);
    userButton->setEffectGrow();
    userButton->clicked.connect(this, &MainWindow::OnUserButtonClicked);
    //! alignment is relative to the parent: without a full screen frame the button would
    //! sit in the middle of the screen
    auto *userFrame = new GuiFrame(width, height);
    userFrame->append(userButton);

    //! like the Wii U Menu's badge for a linked online account (own design, not a network logo)
    if (account->isNetwork) {
        auto *onlineBadgeImage = children.make<GuiImage>(children.texture("onlineBadge.png"));
        onlineBadgeImage->setScale(1.0f / 1.5f);
        onlineBadgeImage->setAlignment(ALIGN_LEFT | ALIGN_TOP);
        onlineBadgeImage->setPosition(userButton->getOffsetX() + userButton->getWidth() - 30.0f, userButton->getOffsetY() + 6.0f);
        userFrame->append(onlineBadgeImage);
    }
    appendDrc(userFrame);
}

void MainWindow::OnUserButtonClicked(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    openAccountSelect(true);
}

void MainWindow::openUserCheck(bool unselected, const std::string &error) {
    userCheckPending = true;
    BootTrace::session().mark("user-check");
    auto retry    = [this] { openAccountSelect(false); };
    auto original = [this, unselected] {
        const auto reason = requestOriginalMenu();
        if (!reason.empty()) openUserCheck(unselected, reason);
    };
    openListMenu("Check Wii U user", ProfileHandoff::unavailable(unselected, error, retry, original));
}

void MainWindow::openAccountSelect(bool allowCancel) {
    if (libraryGrid) static_cast<GuiIconGrid *>(libraryGrid)->cancelPointer();
    if (accountFrame != nullptr || launchInProgress) {
        return;
    }
    BootTrace::session().mark("picker-read");
    const auto active = Accounts::currentIdentity();
    const auto images = StartupHealth::session().recovering() || !sessionUser.active() ? Accounts::Images::None : Accounts::Images::All;
    auto accounts     = ProfileHandoff::matchesSession(sessionUser, active) ? Accounts::list(images) : std::vector<Accounts::Account>{};
    if (!ProfileHandoff::canPick(sessionUser, active, accounts)) {
        if (allowCancel && StartupHealth::session().recovering()) return showNotice("No active user found");
        return openUserCheck(active.unselected);
    }
    if (!sessionUser.active()) {
        // A successful retry keeps the read-only defaults chosen before the
        // grid was built. Only the next start may load personal settings.
        sessionUser = active;
    }
    accountFrame = new AccountSelectFrame(width, height, accounts, active.slot, allowCancel);
    accountFrame->accountChosen.connect(this, &MainWindow::OnAccountChosen);
    accountFrame->cancelled.connect(this, &MainWindow::OnAccountSelectCancelled);
    append(accountFrame);
    BootTrace::session().mark("picker-ready");
}

void MainWindow::closeAccountSelect() {
    if (accountFrame == nullptr) {
        return;
    }
    accountFrame->accountChosen.disconnect(this);
    accountFrame->cancelled.disconnect(this);
    remove(accountFrame);
    AsyncExecutor::pushForDelete(accountFrame);
    accountFrame = nullptr;
    //! the A/B press that closed the picker must not reach the grid
    inputCooldown = 15;
}

void MainWindow::OnAccountChosen(AccountSelectFrame *frame, uint8_t slot) {
    if (!frame || frame != accountFrame || launchInProgress) return;
    BootTrace::session().mark("picker-confirm");
    const auto active = Accounts::currentIdentity();
    if (!ProfileHandoff::matchesSession(sessionUser, active)) {
        closeAccountSelect();
        if (StartupHealth::session().recovering()) return openRecovery("Could not verify the active user.");
        return openUserCheck(active.unselected);
    }
    if (ProfileHandoff::staysOnCurrentUser(slot, active.slot)) {
        userCheckPending = false;
        Accounts::rememberChosenThisBoot();
        closeAccountSelect();
        BootTrace::session().mark("user-retained");
        return;
    }

    // Never replace the process account under an active renderer, profile
    // store and library workers. The original menu owns the actual switch.
    const bool allowCancel = frame->canCancel();
    closeAccountSelect();
    const auto back = [this, allowCancel] { openAccountSelect(allowCancel); };
    auto confirm    = ProfileHandoff::confirm([this, back] {
        BootTrace::session().mark("user-handoff");
        const auto error = requestOriginalMenu();
        if (!error.empty()) {
            BootTrace::session().mark("handoff-blocked");
            openListMenu("Could not open Wii U Menu", ProfileHandoff::failed(error, back));
        }
       },
                                              back);
    openListMenu("Change user?", std::move(confirm), 1);
}

void MainWindow::OnAccountSelectCancelled(AccountSelectFrame *frame) {
    closeAccountSelect();
}

namespace {
    constexpr const char *SETTINGS_DIR    = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *LAST_TITLE_FILE = "fs:/vol/external01/wiiu/launchiine/lastTitle.txt";
} // namespace

uint64_t MainWindow::loadLastTitle() {
    if (StartupHealth::session().recovering()) return 0;
    if (!QuickSettings::usesSharedStore()) {
        const auto &recent = QuickSettings::get().recent;
        return recent.empty() ? 0 : recent.front();
    }
    uint8_t *buffer = nullptr;
    uint32_t size   = 0;
    if (FSUtils::LoadFileToMem(LAST_TITLE_FILE, &buffer, &size, 64) <= 0 || buffer == nullptr) {
        return 0;
    }
    std::string text((const char *) buffer, size);
    free(buffer);
    uint64_t titleId = StartupFocus::parse(text);
    DEBUG_FUNCTION_LINE("Last title: %016llX", titleId);
    return titleId;
}

void MainWindow::saveLastTitle(uint64_t titleId) {
    if (!QuickSettings::usesSharedStore()) return;
    if (titleId == 0) {
        return;
    }
    FSUtils::CreateSubfolder(SETTINGS_DIR);
    char text[32];
    int len = snprintf(text, sizeof(text), "%016" PRIX64 "\n", titleId);
    if (FSUtils::saveBufferToFile(LAST_TITLE_FILE, text, len) != len) {
        DEBUG_FUNCTION_LINE("Failed to save last title");
    }
}

void MainWindow::stopTitleLoader() {
    if (!titleLoader.valid()) return;
    // Start cancellation for independent transfers together. A failed
    // preflight or a returning applet never enters this path.
    const auto before = OSGetTime();
    gameList.stopLoading();
    GameDb::requestStop();
    flushScreenSettings(true);
    if (browser) browser->stop();
    Updates::stop();
    GameDb::stop();
    titleLoader.wait();
    titleLoader = {};
    DEBUG_FUNCTION_LINE("Menu workers stopped in %lld ms", OSTicksToMilliseconds(OSGetTime() - before));
}

MainWindow::~MainWindow() {
    stopTitleLoader();
    plaza.reset(); // drop borrowed icons before the grid and its folders
    gameList.titleListChanged.disconnect(this);
    gameList.titleUpdated.disconnect(this);
    // Only the TV corner badge can be detached at shutdown.
    if (!gridOnTv) appendTv(swapTvFrame);
    while (!tvElements.empty()) {
        auto *element = tvElements.back();
        remove(element);
        delete element;
    }
    while (!drcElements.empty()) {
        auto *element = drcElements.back();
        remove(element);
        delete element;
    }

    delete keyboardInstance;
    keyboardInstance = nullptr;
}

void MainWindow::observeWireless(WPadInput &pad) {
    if (pad.takeDiscontinuity()) cancelInput(pad.chanIdx);
    if (!StartupHealth::session().recovering() && pad.restoreLabels(lastWpadChannel)) setBadgeController(pad.isWiiRemote());
}

void MainWindow::cancelInput(int channel) {
    if (libraryGrid) static_cast<GuiIconGrid *>(libraryGrid)->cancelPointer(channel);
    if (auto &page = menuActions.shelf) {
        page->pointer.clear(channel);
        if (!channel) page->drawn = false;
    }
    if (!channel) visibleHints = {};
    for (int i = 0; i < 4; ++i)
        if (!channel || i + 1 == channel) pointerValid[i] = false;
}

void MainWindow::releaseVideo() {
    usbLaunch.cancel(gameList);
    // Drain buffered confirm/touch input while the first restored frames
    // are drawn. Preserve any longer block and any outstanding handoff.
    inputCooldown = std::max(inputCooldown, 3u);
    frameIntervals.reset();
    frameMetrics.reset();
    tvInfo->releaseLayer();
}

void MainWindow::resumeVideo() {
    // Cancel an uncommitted animation. A return to the very same process
    // after a committed request is different: its workers are already gone.
    finishSplash(true);
    if (launchInProgress) {
        BootTrace::session().mark("handoff-returned");
        return interruptedHandoff();
    }
    if (keyboardInstance) keyboardInstance->resuming();
    if (StartupHealth::session().recovering() || !sessionUser.active()) return;
    verifyResumeIdentity(Accounts::currentIdentity());
}

void MainWindow::verifyResumeIdentity(Accounts::Identity active) {
    if (ProfileHandoff::matchesSession(sessionUser, active)) return;

    BootTrace::session().mark("foreground-user-check");
    // A work result or keyboard callback must never reopen the previous
    // user's UI above the blocking identity check.
    if (browser) browser->cancelView();
    if (keyboardInstance) {
        if (keyboardInstance->isOpen()) libraryGrid->clearState(GuiElement::STATE_DISABLED);
        keyboardInstance->dismiss();
    }
    pendingKeyboardFrames = 0;
    libraryKeyboard       = {};
    libraryPrefill.clear();
    onFolderName = {};
    closeAccountSelect();
    closeListMenu();
    openUserCheck(active.unselected, active.active() ? "Wii U user changed. Return to the Wii U Menu." : "");
}

void MainWindow::updateEffects() {
    ScreenElements::forEach(drcElements, tvElements, [](GuiElement *element) { element->updateEffects(); });
    finishSplash(false);
    if (usbLaunch.pending()) usbLaunch.poll(gameList, OSGetTime());
}

void MainWindow::process(CVideo *video) {
    //! apply results of the background title loader on this (the render) thread
    auto *grid        = activeGrid();
    const auto before = grid->getSelectedGame();
    gameList.pollEvents();
    flushScreenSettings();
    // Give the first usable grid its full hint interval, even on slow boots.
    hintTimer.advance(dialogActive() || !grid->canShowHints());
    if (inputCooldown > 0) {
        inputCooldown--;
    }

    if (!launchInProgress) {
        if (!StartupHealth::session().recovering() && catalog.sync(gameList)) detailsDirty = true;
        if (reportRefresh && !GameDb::busy()) {
            reportRefresh = false;
            showNotice(GameDb::lookupIncomplete() ? "GameTDB incomplete. Kept cached details." : "GameTDB matched " + std::to_string(catalog.matched()) + " of " + std::to_string(catalog.size()));
        }
    }
    ScreenElements::forEach(drcElements, tvElements, [this](GuiElement *element) {
        if (element != tvInfo) element->process();
    });
    if (grid && grid->getDisplayOrderVersion() != displayOrderVersionSent) {
        displayOrderVersionSent = grid->getDisplayOrderVersion();
        auto order              = grid->getDisplayOrder();
        gameList.setDisplayOrder(order);
        catalog.setDisplayOrder(std::move(order));
    }
    // A grid rebuild can change the selection during process(). Only copy
    // strings or take the title-list lock when a displayed field may differ.
    const auto selected = grid->getSelectedGame();
    if (StartupFocus::changedBeforeDraw(before, selected) && !dialogActive()) inputCooldown = std::max(inputCooldown, 1u);
    if (const auto &page = menuActions.shelf) {
        if (!page->visible.empty()) gameList.uploadVisible(page->tiles[page->local()].liveId, page->visible);
    } else
        gameList.uploadVisible(selected, grid->visibleIds());
    if (detailsDirty || detailsTitle != selected) {
        updateTvInfo(selected);
        detailsTitle = selected;
        detailsDirty = false;
    }
    if (!launchInProgress) catalog.prefetch(grid->resultPosition());
    // Keep the TV cover queue from replacing the requested edition.
    if (!menuActions.coverPreview) tvInfo->process();
    bool prepareDetails = true;
    if (!launchInProgress && !StartupHealth::session().recovering()) {
        // No textures or artwork decode on the first interactive frame.
        const auto &prefs = QuickSettings::get();
        const auto mode   = views.current(prefs.plaza, QuickSettings::personal());
        if (!plaza && mode != QuickSettings::Plaza::Off && gridInteractive() && firstGridDrawn) {
            plaza                                          = std::make_unique<PlazaView>(userMiiData.get());
            static_cast<GuiIconGrid *>(libraryGrid)->plaza = tvInfo->plaza = plaza.get();
        } else if (plaza) {
            plaza->advance(mode, prefs.motion, dialogActive(), selected, grid->resultPosition(), catalog, *static_cast<GuiIconGrid *>(libraryGrid), gameList.uploadedIcons());
            if (gridInteractive()) {
                if (const char *notice = plaza->residentNotice(prefs.residents)) showNotice(notice);
            }
        }
        firstGridDrawn |= gridInteractive();
        // The details framebuffer is unnecessary while the companion warms up.
        if (Plaza::companion(mode) || mode == Plaza::Mode::Gallery) prepareDetails = plaza && plaza->unavailable(mode);
    }
    if (prepareDetails) tvInfo->prepareLayer(video);
    processKeyboard();
    if (browser && !launchInProgress) browser->poll();
}

void MainWindow::requestFolderName(FolderNameAction action) {
    onFolderName          = std::move(action);
    pendingKeyboardFrames = 10; // wait for the button that chose the action to be released
}

void MainWindow::processKeyboard() {
    if (pendingKeyboardFrames > 0 && --pendingKeyboardFrames == 0) {
        // Present the form before its first poll. Otherwise a buffered B
        // can open and close the form in one pass and steal the next sample.
        return openTextKeyboard(onFolderName ? 32 : libraryKeyboard ? 64
                                                                    : -1);
    }
    // The keyboard still needs checkResult during its fade-out.
    if (!keyboardInstance || !keyboardInstance->isReady() || !keyboardInstance->checkResult()) {
        return;
    }

    libraryGrid->clearState(GuiElement::STATE_DISABLED);
    inputCooldown = 15;
    if (libraryKeyboard) {
        auto submit = std::exchange(libraryKeyboard, {});
        libraryPrefill.clear();
        const bool confirmed = keyboardInstance->wasConfirmed();
        submit(confirmed, confirmed ? keyboardInstance->getResult() : std::string{});
        return;
    }
    auto submitName = std::exchange(onFolderName, {});
    if (!keyboardInstance->wasConfirmed()) {
        return;
    }

    const auto result = keyboardInstance->getResult();
    if (submitName) {
        const auto name = Folders::cleanName(result);
        if (!name.empty()) {
            submitName(name);
        }
        return;
    }
    DEBUG_FUNCTION_LINE_VERBOSE("Search submitted");
    applySearch(result);
}

bool MainWindow::isKeyboardOpen() const {
    return keyboardInstance != nullptr && keyboardInstance->isOpen();
}

void MainWindow::OnGameTitleListChanged(GameList *list) {
    detailsDirty = true;
    libraryGrid->OnGameTitleListUpdated(list);
    const auto id = startupFocus.pending();
    if (!id || libraryGrid->isSearching() || !list->getGameInfo(id)) return;
    if (libraryGrid->getSelectedGame() != id) {
        // Rows can show a favorite outside its folder. With history off
        // the saved game may only be accessible from inside that folder.
        libraryGrid->jumpTo(id);
        if (libraryGrid->getSelectedGame() != id) {
            libraryGrid->openFolder(Folders::folderOf(id));
            libraryGrid->jumpTo(id);
        }
    }
    if (libraryGrid->getSelectedGame() == id) {
        gameList.setFocusTitle(id);
        startupFocus.cancel();
    }
}

void MainWindow::resetStartupFocus() {
    startupFocus.cancel();
    sharedLaunchId = 0;
}

void MainWindow::OnGameTitleUpdated(gameInfo *info) {
    if (info->titleId == detailsTitle) detailsDirty = true;
    libraryGrid->OnGameTitleUpdated(info);
}

void MainWindow::update(GuiController *controller) {
    //! the switch button badge follows the controller used last
    const bool newTouch = (controller->chan & GuiTrigger::CHANNEL_1) && QuickMenu::newTouch(controller->data.touched, controller->data.validPointer, controller->lastData.touched);
    if (controller->data.buttons_d != 0 || newTouch) {
        startupFocus.cancel();
        hintTimer.wake();
        lastWpadChannel = (controller->chan & GuiTrigger::CHANNEL_1) ? -1 : controller->chanIdx - 1;
        if (!StartupHealth::session().recovering()) Controllers::activate(lastWpadChannel);
        bool wiiRemote = (controller->chan & GuiTrigger::CHANNEL_1) == 0 && static_cast<const WPadInput *>(controller)->isWiiRemote();
        setBadgeController(wiiRemote);
    }

    if (testControllerInput(*controller)) return;
    if (InputFrame::ambiguous(controller->data)) return cancelInput();

    //! buttons for every controller (Pro Controller / Wii Remote too, without a GamePad)
    bool idle = !dialogActive() && !isInputBlocked();
    if (idle && libraryGrid != nullptr && tvInfo != nullptr) {
        if (activeGrid()->isSearching() && (controller->data.buttons_d || newTouch)) {
            libraryGrid->anchorSearch();
        }
        const auto pressed = controller->data.buttons_d;
        if (pressed & (GuiTrigger::STICK_R_RIGHT | GuiTrigger::STICK_R_LEFT | GuiTrigger::STICK_R_UP | GuiTrigger::STICK_R_DOWN)) {
            if (StartupHealth::session().recovering() || newTouch) return;
            if (pressed == GuiTrigger::STICK_R_DOWN) openGameFolders();
            else if (pressed == GuiTrigger::STICK_R_UP)
                openViewSwitcher([] {});
            else if (pressed == GuiTrigger::STICK_R_RIGHT || pressed == GuiTrigger::STICK_R_LEFT) {
                views.cycle(QuickSettings::get().plaza, QuickSettings::personal(), pressed == GuiTrigger::STICK_R_RIGHT);
                static_cast<GuiIconGrid *>(libraryGrid)->cancelPointer();
                inputCooldown = 2;
            }
            return;
        }
        if (handleGridTap(*controller)) return;
        if (controller->data.buttons_d & GuiTrigger::BUTTON_ZR) {
            if (activeGrid()->isSearching()) openSearchTools();
            else
                openQuickMenu(false);
            return;
        }
        if (controller->data.buttons_d & GuiTrigger::BUTTON_ZL) {
            openSettings();
            return;
        }
        if (controller->data.buttons_d & GuiTrigger::BUTTON_PLUS) {
            search();
            return;
        }
        if (controller->data.buttons_d & GuiTrigger::BUTTON_X) {
            setGridOnTv(!gridOnTv);
            return;
        }
        if (controller->data.buttons_d & GuiTrigger::BUTTON_MINUS) {
            openAccountSelect(true);
            return;
        }
        //! Wii Remote: the system keeps HOME for its HOME Menu, so B opens the launchiine menu
        //! on the main grid, where B has nothing to close (in a folder or a search it goes back)
        bool wiiRemote = (controller->chan & GuiTrigger::CHANNEL_1) == 0 && static_cast<const WPadInput *>(controller)->isWiiRemote();
        if (wiiRemote && (controller->data.buttons_d & GuiTrigger::BUTTON_B)) {
            GuiTitleBrowser *grid = activeGrid();
            if (grid != nullptr && grid->getCurrentFolder() == 0 && !grid->isSearching()) {
                openSettings();
                return;
            }
        }
    }

    if (accountFrame != nullptr) {
        //! the user picker takes all input while it is open
        accountFrame->update(controller);
    } else if (listMenu && menuActions.shelf) {
        updateShelf(controller, newTouch);
    } else if (listMenu != nullptr) {
        const auto direction = controller->data.buttons_d;
        if ((menuActions.leftRow >= 0 || menuActions.rightRow >= 0) && (direction & (GuiTrigger::BUTTON_LEFT | GuiTrigger::BUTTON_RIGHT))) {
            const auto row = menuActions.horizontal(direction == GuiTrigger::BUTTON_LEFT, direction == GuiTrigger::BUTTON_RIGHT);
            if (row >= 0 && !controller->data.touched) OnListMenuChosen(listMenu, row);
            return; // A mixed direction/confirm must not reach the Start button.
        }
        listMenu->update(controller);
    } else if (controller->chan & GuiTrigger::CHANNEL_1) {
        const bool startedOnTv = gridOnTv;
        uint32_t drcSize       = drcElements.size();

        for (uint32_t i = 0; (i < drcSize) && (i < drcElements.size()); ++i) {
            drcElements[i]->update(controller);
        }
        //! grid on the TV: the GamePad buttons drive it, touches on the GamePad stay there
        if (startedOnTv && gridOnTv && libraryGrid) {
            auto *pad              = const_cast<GuiController *>(controller);
            bool touched           = pad->data.touched;
            bool validPointer      = pad->data.validPointer;
            pad->data.touched      = false;
            pad->data.validPointer = false;
            libraryGrid->update(controller);
            pad->data.touched      = touched;
            pad->data.validPointer = validPointer;
        }
    } else {
        //! wireless controllers (Pro Controller, Wii Remote, Classic Controller) drive the grid
        //! wherever it is. Their pointer only makes sense on the TV.
        auto *pad         = const_cast<GuiController *>(controller);
        bool validPointer = pad->data.validPointer;
        int32_t pointerX  = pad->data.x;
        int32_t pointerY  = pad->data.y;
        //! the TV pointer must not click anything on the GamePad screen
        auto pointerOff = [pad]() {
            pad->data.validPointer = false;
            pad->data.x            = WPadInput::OFF_SCREEN;
            pad->data.y            = WPadInput::OFF_SCREEN;
        };
        auto pointerBack = [pad, validPointer, pointerX, pointerY]() {
            pad->data.validPointer = validPointer;
            pad->data.x            = pointerX;
            pad->data.y            = pointerY;
        };
        bool tvShowsInfo = !gridOnTv;
        if (tvShowsInfo && validPointer && pad->data.buttons_d == GuiTrigger::BUTTON_A && idle) {
            //! a Wii Remote pointing at the TV while the TV only shows the game info: there is
            //! nothing to click there, and A used to launch the game selected on the GamePad.
            //! Bring the grid to the TV instead, so the pointer can select and launch.
            setGridOnTv(true);
            return;
        }
        if (tvShowsInfo) {
            //! grid on the GamePad, game info on the TV
            pointerOff();
            uint32_t drcSize = drcElements.size();
            for (uint32_t i = 0; (i < drcSize) && (i < drcElements.size()); ++i) {
                drcElements[i]->update(controller);
            }
            pointerBack();
        } else {
            uint32_t tvSize = tvElements.size();
            for (uint32_t i = 0; (i < tvSize) && (i < tvElements.size()); ++i) {
                tvElements[i]->update(controller);
            }
        }
    }

    if (controller->chanIdx >= 1 && controller->chanIdx <= 4 && controller->data.validPointer) {
        int32_t wpadIdx = controller->chanIdx - 1;
        float posX      = controller->data.x;
        float posY      = controller->data.y;
        pointerImg[wpadIdx]->setPosition(posX, posY);
        pointerImg[wpadIdx]->setAngle(controller->data.pointerAngle);
        pointerValid[wpadIdx] = true;
    }
}

void MainWindow::drawContent(CVideo *video, bool onTv) {
    // CVideo has cleared this display. A translucent warning must never
    // reveal another user's library, even during a failed handoff or retry.
    if (hidesSession()) {
        if (accountFrame) accountFrame->draw(video);
        else if (listMenu)
            listMenu->draw(video);
        return;
    }
    if (menuActions.shelf && listMenu) return listMenu->draw(video);
    for (auto *element : (onTv ? tvElements : drcElements)) element->draw(video);
    if (onTv == gridOnTv) drawHints(video);
}

void MainWindow::drawDrc(CVideo *video) {
    drawContent(video, false);

    for (int32_t i = 0; i < 4; i++) {
        if (pointerValid[i]) {
            pointerImg[i]->setAlpha(0.5f);
            pointerImg[i]->draw(video);
            pointerImg[i]->setAlpha(1.0f);
        }
    }

    if (!hidesSession() && keyboardInstance != nullptr && keyboardInstance->isReady()) {
        keyboardInstance->drawDRC();
    }
}

void MainWindow::drawTv(CVideo *video) {
    drawContent(video, true);

    for (int32_t i = 0; i < 4; i++) {
        if (pointerValid[i]) {
            pointerImg[i]->draw(video);
            pointerValid[i] = false;
        }
    }
    if (!hidesSession() && keyboardInstance != nullptr && keyboardInstance->isReady()) {
        keyboardInstance->drawTV();
    }
}

void MainWindow::SetupMainView() {
    //! start on the title that was launched last
    auto *grid = new GuiIconGrid(width, height, startupFocus.pending());
    grid->setCatalog(&catalog);
    gridOpening = QuickSettings::get().motion && !QuickSettings::get().ultraFast && !StartupHealth::session().recovering();
    if (gridOpening) {
        grid->setEffect(EFFECT_FADE, 10, 255);
        grid->setState(GuiElement::STATE_DISABLED);
        grid->effectFinished.connect(this, &MainWindow::OnOpenEffectFinish);
    }
    libraryGrid = grid;
    connectGridSignals();
    const auto &pinned = QuickSettings::get().pinnedSearch;
    if (!pinned.empty()) applySearch(pinned);

    appendDrc(libraryGrid);

    tvInfo = new TvInfoFrame(width, height);
    appendTv(tvInfo);

    setupSwapButton();
    if (!StartupHealth::session().recovering()) loadScreenSettings();
}

namespace {
    constexpr const char *SCREEN_SETTINGS = "fs:/vol/external01/wiiu/launchiine/screens.txt";
}

void MainWindow::setupSwapButton() {
    //! GamePad: round button top right (textures 1.5x)
    auto *swapImage = children.make<GuiImage>(children.texture("swapButton.png"));
    swapImage->setScale(1.0f / 1.5f);
    auto *swapButton = children.make<GuiButton>(swapImage->getWidth() / 1.5f, swapImage->getHeight() / 1.5f);
    swapButton->setImage(swapImage);
    swapButton->setAlignment(ALIGN_RIGHT | ALIGN_TOP);
    swapButton->setPosition(-6, 2);
    swapButton->setTrigger(&swapTouchTrigger);
    swapButton->setEffectGrow();
    swapButton->clicked.connect(this, &MainWindow::OnSwapButtonClicked);
    auto *swapFrame = new GuiFrame(width, height);
    swapFrame->append(swapButton);

    //! small round badge with the button, on the switch button's lower right edge
    auto *badgeData = children.texture("buttonBadge.png");
    swapFrame->append(makeBadge(badgeData, badgeText, ALIGN_RIGHT | ALIGN_TOP, -2, -64));
    appendDrc(swapFrame);

    //! TV: corner piece bottom right while the grid is on the TV (a hint for the X button)
    auto *swapTvImage = children.make<GuiImage>(children.texture("swapTvCorner.png"));
    swapTvImage->setScale(1.0f / 1.5f);
    swapTvImage->setAlignment(ALIGN_RIGHT | ALIGN_BOTTOM);
    swapTvFrame = new GuiFrame(width, height);
    swapTvFrame->append(swapTvImage);
    swapTvFrame->append(makeBadge(badgeData, badgeTvText, ALIGN_RIGHT | ALIGN_BOTTOM, -10, 10));
}

GuiFrame *MainWindow::makeBadge(GuiImageData *badgeData, GuiText *&text, int32_t alignment, float x, float y) {
    auto *frame = children.make<GuiFrame>(36, 36);
    frame->setAlignment(alignment);
    frame->setPosition(x, y);
    auto *image = children.make<GuiImage>(badgeData);
    image->setScale(1.0f / 1.5f);
    image->setAlignment(ALIGN_CENTER | ALIGN_MIDDLE);
    text = children.make<GuiText>(badgeWiiRemote ? "1" : "X", 22, Theme::textMuted());
    text->setAlignment(ALIGN_CENTER | ALIGN_MIDDLE);
    text->setPosition(0, 1);
    frame->append(image);
    frame->append(text);
    return frame;
}

void MainWindow::setBadgeController(bool wiiRemote) {
    const auto &device = Controllers::get(lastWpadChannel);
    const char *key    = wiiRemote ? "1" : device.shortKey(Controllers::Button::X);
    if (listMenu) listMenu->setKeys(device, wiiRemote);
    if ((wiiRemote == badgeWiiRemote && badgeKey == key) || !badgeText || !badgeTvText) return;
    badgeWiiRemote = wiiRemote;
    badgeKey       = key;
    for (auto *badge : {badgeText, badgeTvText}) {
        badge->setFontSize(badgeKey.size() > 2 ? 14 : 22);
        badge->setText(key);
    }
}

void MainWindow::OnSwapButtonClicked(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    if (listMenu == nullptr && accountFrame == nullptr && !launchInProgress) {
        setGridOnTv(!gridOnTv);
    }
}

void MainWindow::setGridOnTv(bool onTv, bool remember) {
    if (onTv == gridOnTv || !tvInfo || !libraryGrid) return;
    GuiElement *grid    = libraryGrid;
    GuiElement *details = tvInfo;
    if (!ScreenElements::swapViews(drcElements, tvElements, onTv ? grid : details, onTv ? details : grid)) return;
    gridOnTv = onTv;
    if (libraryGrid) static_cast<GuiIconGrid *>(libraryGrid)->cancelPointer();
    // Other controllers are still sampled this frame. Do not let them
    // activate a tile on the new screen before it has been drawn.
    if (remember && !inputCooldown) inputCooldown = 1;
    if (onTv) appendTv(swapTvFrame);
    else
        removeTv(swapTvFrame);
    DEBUG_FUNCTION_LINE("Icon grid on the %s", onTv ? "TV" : "GamePad");
    if (!remember) screenPreference.load(onTv);
    else if (!StartupHealth::session().recovering())
        screenPreference.change(onTv);
}

void MainWindow::loadScreenSettings() {
    uint8_t *buffer = nullptr;
    uint32_t size   = 0;
    if (FSUtils::LoadFileToMem(SCREEN_SETTINGS, &buffer, &size, 256) <= 0 || buffer == nullptr) {
        return;
    }
    std::string text((const char *) buffer, size);
    free(buffer);
    if (text.find("gridOnTv=1") != std::string::npos) {
        setGridOnTv(true, false);
    }
}

void MainWindow::flushScreenSettings(bool leaving) {
    const bool ok = screenPreference.advance([](bool onTv) {
        const std::string text = std::string("gridOnTv=") + (onTv ? "1" : "0") + "\ntvInfo=1\n";
        FSUtils::CreateSubfolder(SETTINGS_DIR);
        return FSUtils::saveBufferToFile(SCREEN_SETTINGS, text.data(), text.size()) == (int32_t) text.size();
    },
                                             leaving);
    if (!ok) {
        DEBUG_FUNCTION_LINE("Failed to save screen preference");
        if (!leaving) showNotice("Screen change is temporary. Check the SD card.");
    }
}

void MainWindow::updateTvInfo(uint64_t titleId) {
    std::string name;
    std::string dbId;
    const char *storage = "";
    GuiImageData *icon  = nullptr;
    if (Folders::isFolder(titleId)) {
        name = Folders::folderName(titleId);
    } else {
        gameInfo *info = gameList.getGameInfo(titleId);
        if (info != nullptr) {
            name    = info->longName.empty() ? info->name : info->longName;
            dbId    = catalog.keyFor(titleId);
            icon    = info->imageData;
            storage = storageLabel(*info);
        }
    }
    tvInfo->showTitle(titleId, name, dbId, icon, storage); // cheap when nothing changed
}

void MainWindow::openGameFolders() {
    if (StartupHealth::session().recovering() || !libraryGrid || dialogActive()) return;
    if (!browser || browser->needsReset()) {
        emulators.reset();
        browser = std::make_unique<LibraryBrowser>(*this);
    }
    browser->open({}, true);
}

void MainWindow::openUniversal() {
    if (StartupHealth::session().recovering()) {
        onFolderName          = {};
        pendingKeyboardFrames = 10;
        return;
    }
    if (!browser || browser->needsReset()) {
        emulators.reset();
        browser = std::make_unique<LibraryBrowser>(*this);
    }
    browser->open(activeGrid()->filterText());
}

void MainWindow::search() {
    if (!libraryGrid) {
        return;
    }

    if (dialogActive() || isInputBlocked()) {
        return;
    }
    onFolderName = {};
    Sounds::play(Sounds::Id::Menu);
    openTextKeyboard(-1);
}

void MainWindow::openTextKeyboard(int32_t maxTextLength) {
    if (libraryGrid) static_cast<GuiIconGrid *>(libraryGrid)->cancelPointer();
    if (keyboardInstance == nullptr) {
        keyboardInstance = new KeyboardHelper();
    }
    if (keyboardInstance->isReady() && !keyboardInstance->isOpen()) {
        if (keyboardInstance->openKeyboard(maxTextLength, lastWpadChannel, libraryKeyboard ? libraryPrefill : onFolderName ? std::string()
                                                                                                                           : activeGrid()->filterText())) {
            libraryGrid->setState(GuiElement::STATE_DISABLED);
            return;
        }
    }
    onFolderName = {};
    if (libraryKeyboard) {
        auto cancel = std::exchange(libraryKeyboard, {});
        libraryPrefill.clear();
        cancel(false, {});
    }
    showNotice("Keyboard unavailable. Try Browse by platform.");
}

void MainWindow::OnOpenEffectFinish(GuiElement *element) {
    //! once the menu is open reset its state and allow it to be "clicked/hold"
    if (element == libraryGrid) gridOpening = false;
    element->effectFinished.disconnect(this);
    element->clearState(GuiElement::STATE_DISABLED);
}

void MainWindow::retireSplash(GuiElement *element) {
    DEBUG_FUNCTION_LINE_VERBOSE("Remove %p", (void *) element);
    //! remove element from draw list and push to delete queue
    remove(element);
    AsyncExecutor::pushForDelete(element);
}

bool MainWindow::dialogActive() const {
    return listMenu || accountFrame || launchInProgress || isKeyboardOpen() || pendingKeyboardFrames > 0;
}

void MainWindow::openSettings() {
    if (dialogActive()) {
        return;
    }
    size_t games = 0, usb = 0;
    for (const auto *info : gameList.snapshot()) {
        if (isCatalogTitleId(info->titleId)) {
            ++games;
            usb += isUsbTitle(*info);
        }
    }
    std::string header = std::to_string(games) + " games   ·   " + std::to_string(usb) + " USB";
    MenuActions options;
    options.add("Quick menu", [this] { openQuickMenu(true); });
    options.add("Library and layout", [this] { openLibraryTools(); });
    options.add("System dashboard", [this] { openSystemDashboard(); });
    options.add("Controller Center", [this] { openControllerCenter(); });
    options.add("System apps", [this] { openApplets(); });
    options.add("Users", [this] { openUsers(); });
    options.add("Original Wii U Menu", [this] { openOriginalMenu(); });
    options.add(std::string("Themes   ·   ") + Theme::name(Theme::current()), [this] { openThemes(); });
    openListMenu(header, std::move(options));
}

void MainWindow::requestCatalogRefresh() {
    if (GameDb::busy()) {
        showNotice("GameTDB lookup in progress");
        return;
    }
    catalog.sync(gameList, true);
    detailsDirty  = true;
    reportRefresh = catalog.size() > 0;
    showNotice(reportRefresh ? "Refreshing game details and missing covers" : "Waiting for game details");
}

void MainWindow::interruptedHandoff() {
    // No timer or repeated title request. Keep the stopped session locked
    // and expose only an explicit, fresh menu request. Applets stay live.
    handoffReturned = true;
    MenuActions menu;
    menu.silent = true;
    menu.detail = "The Wii U returned to a stopped launcher.";
    menu.hint   = "If the switch stalls, restart the menu.";
    menu.back   = [this] { interruptedHandoff(); };
    menu.add("Keep waiting", menu.back);
    menu.add("Restart menu", [this] {
        BootTrace::session().mark("menu-restart");
        SYSLaunchMenu();
    });
    openListMenu("Waiting for Wii U", std::move(menu));
}

void MainWindow::openOriginalMenu() {
    const auto error = requestOriginalMenu();
    if (!error.empty()) showNotice(error);
}

std::string MainWindow::requestOriginalMenu() {
    if (auto error = MenuFallback::prepare(); !error.empty()) return error;
    DEBUG_FUNCTION_LINE("Original menu handoff prepared and verified");
    launchInProgress = true;
    setMusicEnabled(false);
    gameList.setPaused(true);
    BootTrace::session().mark("menu-worker-stop");
    stopTitleLoader();
    BootTrace::session().mark("menu-request");
    SYSLaunchMenu();
    return {};
}

void MainWindow::openThemes() {
    ThemeMenu picker(
            [this](const std::string &title, MenuActions menu, int32_t row) { openListMenu(title, std::move(menu), row); },
            [this] { openSettings(); },
            [this] {
                // Rebuild both screens only after the new theme was saved.
                launchInProgress = true;
                gameList.setPaused(true);
                stopTitleLoader();
                SYSLaunchMenu();
            });
    picker.open();
}

void MainWindow::connectGridSignals() {
    libraryGrid->gameSelectionChanged.connect(this, &MainWindow::OnGameSelectionChange);
    libraryGrid->gameLaunchClicked.connect(this, &MainWindow::OnGameLaunchSplashScreen);
    libraryGrid->folderMenuRequested.connect(this, &MainWindow::OnFolderMenuRequested);
}

void MainWindow::OnFolderMenuRequested(GuiTitleBrowser *element, uint64_t titleId) {
    if (!element || dialogActive()) {
        return;
    }
    const auto neighbor = element->neighborOf(titleId);
    if (Folders::isFolder(titleId)) {
        openFolderSettings(titleId, neighbor);
        return;
    }

    MenuActions options;
    auto destination = [&](const std::string &label, uint64_t folder) {
        options.add("Move to " + label, [this, titleId, folder, neighbor] { moveTitle(titleId, folder, neighbor); });
    };
    const auto current = Folders::folderOf(titleId);
    const auto natural = Folders::naturalFolder(titleId);
    if (current != 0) {
        destination("Main grid", 0);
    }
    if (natural != 0 && natural != current) {
        destination(Folders::folderName(natural) + " folder", natural);
    }
    for (const auto &folder : Folders::userFolders()) {
        if (folder.id != current) {
            destination(folder.name, folder.id);
        }
    }
    if (isCatalogTitleId(titleId) && !StartupHealth::session().recovering()) {
        options.add("Controller profile", [this, titleId] {
            chooseControllerProfile("T:" + titleIdText(titleId), gridLabel(titleId), [] {});
        });
    }
    options.add("New folder...", [this, titleId, neighbor] {
        requestFolderName([this, titleId, neighbor](const std::string &name) {
            moveTitle(titleId, Folders::createFolder(name), neighbor);
        });
    });
    const auto *info = gameList.getGameInfo(titleId);
    openListMenu(!info || info->name.empty() ? "Game options" : info->name, std::move(options));
}

void MainWindow::openFolderSettings(uint64_t folder, uint64_t neighbor) {
    MenuActions options;
    options.add("Change color", [this, folder] { openFolderColors(folder); });
    if (Folders::isUserFolder(folder)) {
        options.add("Rename", [this, folder] {
            requestFolderName([this, folder](const std::string &name) {
                Folders::renameFolder(folder, name);
                refreshFolderViews({folder}, "Renamed to \"" + name + "\"");
            });
        });
        options.add("Delete folder", [this, folder, neighbor] { confirmDeleteFolder(folder, neighbor); });
    }
    openListMenu("Folder settings: " + Folders::folderName(folder), std::move(options));
}

void MainWindow::openFolderColors(uint64_t folder) {
    MenuActions options;
    for (const auto &choice : Folders::colorChoices()) {
        options.add(choice.name, [this, folder, rgb = choice.rgb] {
            Folders::setFolderColor(folder, rgb);
            refreshFolderViews({folder}, "");
        });
    }
    openListMenu("Color of " + Folders::folderName(folder), std::move(options));
}

void MainWindow::confirmDeleteFolder(uint64_t folder, uint64_t neighbor) {
    MenuActions options;
    const auto name = Folders::folderName(folder);
    options.add("Delete (games go to the main grid)", [this, folder, neighbor, name] {
        Folders::deleteFolder(folder);
        refreshFolderViews({neighbor}, "Deleted the folder \"" + name + "\"");
    });
    options.add("Cancel", {});
    openListMenu("Delete \"" + name + "\"?", std::move(options));
}

void MainWindow::openListMenu(const std::string &title, MenuActions actions, int32_t selection) {
    if (libraryGrid) static_cast<GuiIconGrid *>(libraryGrid)->cancelPointer();
    closeListMenu();
    menuActions = std::move(actions).page(selection, [this, title](MenuActions all, int32_t row) {
        openListMenu(title, std::move(all), row);
    });
    if (auto &page = menuActions.shelf) {
        if (!page->total || page->tiles.size() != menuActions.size() || page->tiles.size() != page->end() - page->first()) {
            menuActions = {};
            return showNotice("Library changed. Please reopen.");
        }
        // This screen consumes fresh edges only and rejects input before
        // presentation. Keep the long debounce for returning to Classic.
        inputCooldown = 1;
        page->icon    = [this](uint64_t id) { return static_cast<GuiIconGrid *>(libraryGrid)->displayIcon(id); };
        if (!shelfImages) shelfImages = Shelf::Images{children.texture("shelfCard.png"), children.texture("shelfFocus.png"),
                                                      children.texture("shelfFolder.png"), children.texture("shelfCartridge.png")};
    }
    listMenu = new ListMenuFrame(width, height, title, menuActions, selection, children.dialogImages(), menuActions.shelf ? &*shelfImages : nullptr);
    listMenu->setKeys(Controllers::get(lastWpadChannel), badgeWiiRemote);
    listMenu->optionChosen.connect(this, &MainWindow::OnListMenuChosen);
    listMenu->cancelled.connect(this, &MainWindow::OnListMenuCancelled);
    append(listMenu);
}

void MainWindow::closeListMenu() {
    if (listMenu == nullptr) {
        return;
    }
    listMenu->optionChosen.disconnect(this);
    listMenu->cancelled.disconnect(this);
    remove(listMenu);
    AsyncExecutor::pushForDelete(listMenu);
    testingChannel = -2;
    listMenu       = nullptr;
    menuActions    = {};
    //! the A/B press that closed the menu must not reach the grid
    inputCooldown = 15;
}

void MainWindow::OnListMenuCancelled(ListMenuFrame *menu) {
    if (menu == listMenu) {
        auto back = std::move(menuActions.back);
        closeListMenu();
        if (back) back();
    }
}

void MainWindow::OnListMenuChosen(ListMenuFrame *menu, int32_t index) {
    if (menu != listMenu) {
        return;
    }
    auto action = menuActions.take(index);
    closeListMenu();
    if (action) {
        action();
    }
}

void MainWindow::moveTitle(uint64_t titleId, uint64_t folder, uint64_t neighbor) {
    uint64_t source = Folders::folderOf(titleId);
    Folders::moveTo(titleId, folder);
    DEBUG_FUNCTION_LINE("Moved %016llX from %016llX to %016llX", titleId, source, folder);

    std::string message = folder == 0 ? "Moved to the main grid" : "Moved to \"" + Folders::folderName(folder) + "\"";
    //! still visible (e.g. search results): keep it selected; otherwise the title next to it,
    //! or the folder it went into
    refreshFolderViews({titleId, neighbor, folder}, message);
}

void MainWindow::refreshFolderViews(const std::vector<uint64_t> &preferred, const std::string &message) {
    detailsDirty = true;
    libraryGrid->refreshFolders(preferred);
    showNotice(message);
}

void MainWindow::OnGameSelectionChange(GuiTitleBrowser *, uint64_t selectedIdx) {
    gameList.setFocusTitle(selectedIdx);
}

void MainWindow::OnGameLaunchSplashScreen(GuiTitleBrowser *element, uint64_t titleID) {
    if (dialogActive() || (element && isInputBlocked())) {
        //! A pressed twice, or touch + button in the same frame, or a menu is open
        DEBUG_FUNCTION_LINE("Launch already in progress, ignoring %016llX", titleID);
        return;
    }
    if (isCatalogTitleId(titleID) && !StartupHealth::session().recovering()) {
        return checkControllerProfile(
                "T:" + titleIdText(titleID), [this, titleID] { beginTitleLaunch(titleID); }, [] {});
    }
    beginTitleLaunch(titleID);
}

void MainWindow::beginTitleLaunch(uint64_t titleID) {
    if (TitleLauncher::appletFor(titleID) == TitleLauncher::Applet::Menu) return openOriginalMenu();
    withTitleAccess(titleID, [this, titleID] { inspectTitle(titleID); });
}

void MainWindow::withTitleAccess(uint64_t id, MenuActions::Action action) {
    if (launchInProgress || usbLaunch.pending()) return;
    const auto *info = gameList.getGameInfo(id);
    if (!info || !isCatalogTitleId(id) || !isUsbTitle(*info)) return action();

    // A tile, even one with cached artwork, is not permission to launch.
    // Keep rendering and handling HOME until the worker acknowledges pause.
    const auto until = OSGetTime() + OSMillisecondsToTicks(2500);
    launchInProgress = true;
    BootTrace::session().mark("usb-launch-wait");
    usbLaunch.begin(until, [this, id, action = std::move(action)](UsbLaunchWait::Result result) {
        launchInProgress = false;
        if (result == UsbLaunchWait::Result::Ready) {
            BootTrace::session().mark("usb-launch-check");
            return action();
        }
        inputCooldown = 15;
        if (result == UsbLaunchWait::Result::Cancelled) {
            BootTrace::session().mark("usb-launch-cancelled");
            return;
        }
        if (result == UsbLaunchWait::Result::Busy) {
            BootTrace::session().mark("usb-launch-timeout");
            return launchFailure(id, TitleLauncher::Result::Busy);
        }
        BootTrace::session().mark("usb-launch-unavailable");
        launchFailure(id, TitleLauncher::Result::StorageNotReady);
    });
    usbLaunch.poll(gameList, OSGetTime());
}

void MainWindow::inspectTitle(uint64_t titleID) {
    auto *info = gameList.getGameInfo(titleID);
    if (!info) {
        gameList.setPaused(false);
        launchFailure(titleID, TitleLauncher::Result::Unavailable);
        return;
    }
    const auto before = OSGetTime();
    const auto plan   = TitleLauncher::inspect(titleID, info->mcpInfo);
    DEBUG_FUNCTION_LINE("Launch check route %d in %lld ms", (int) plan.route, OSTicksToMilliseconds(OSGetTime() - before));
    if (plan.route == TitleLauncher::Route::Homebrew) {
        Sounds::play(Sounds::Id::Launch);
        if (QuickSettings::get().motion && !QuickSettings::get().ultraFast) startHomebrew(info);
        else
            dispatch(plan);
        return;
    }
    if (plan.route == TitleLauncher::Route::Wii) {
        // The display chooser may stay open or be cancelled. Reacquire
        // the reader before the live record check on confirmation.
        askWiiDisplay(plan);
        gameList.setPaused(false);
    } else {
        dispatch(plan);
    }
}

void MainWindow::askWiiDisplay(const TitleLauncher::Plan &plan) {
    const auto titleId = plan.id;
    bool gamePad       = WiiDisplay::supportsGamePad(titleId);
    auto options       = WiiDisplay::optionsFor(gamePad);
    MenuActions choices;
    int32_t selection = 0;
    WiiDisplay::Option last;
    bool hasLast = WiiDisplay::lastChoice(titleId, last);
    for (size_t i = 0; i < options.size(); i++) {
        const auto option = options[i];
        if (hasLast && option == last) {
            selection = (int32_t) i;
        }
        choices.add(WiiDisplay::label(option), [this, plan, option] { withTitleAccess(plan.id, [this, plan, option] { dispatch(plan, option); }); });
    }
    openListMenu("Select a display option", std::move(choices), selection);
}

void MainWindow::startHomebrew(gameInfo *info) {
    launchInProgress = true;
    gameList.setPaused(true);
    auto screenFor = [&](bool onTv) {
        auto *screen = new GameSplashScreen(width, height, info, onTv);
        screen->setEffect(EFFECT_FADE, 15, 255);
        screen->setState(GuiElement::STATE_DISABLED);
        screen->effectFinished.connect(this, &MainWindow::OnOpenEffectFinish);
        return screen;
    };
    splash = {info->titleId, screenFor(false), screenFor(true)};
    appendDrc(splash.pad);
    appendTv(splash.tv);
}

void MainWindow::finishSplash(bool interrupted) {
    const auto id = splash.finish(interrupted, [this](GameSplashScreen *screen) { retireSplash(screen); });
    if (!id) return;
    if (!interrupted) {
        if (const auto *info = gameList.getGameInfo(id)) return dispatch(TitleLauncher::inspect(id, info->mcpInfo));
    }
    launchInProgress = false;
    gameList.setPaused(false);
    inputCooldown = 15;
    showNotice(interrupted ? "App start cancelled. Select it again." : "The selected app is no longer available");
}

void MainWindow::showNotice(const std::string &message) {
    libraryGrid->showMessage(message);
}

void MainWindow::dispatch(const TitleLauncher::Plan &plan, std::optional<WiiDisplay::Option> display, MenuActions::Action fail) {
    const auto id    = plan.id;
    launchInProgress = true;
    gameList.setPaused(true);
    const auto before = OSGetTime();
    auto result       = TitleLauncher::launch(
                  plan, [this, id, before] {
                setMusicEnabled(false);
                BootTrace::session().mark("launch-stop");
                stopTitleLoader();
                BootTrace::session().mark("launch-stopped");
                if (!isSystemTitleId(id)) {
                    if (id != sharedLaunchId) saveLastTitle(id);
                    if (!QuickSettings::remember(id)) DEBUG_FUNCTION_LINE("Could not save recent launch");
                }
                DEBUG_FUNCTION_LINE("Launch preparation took %lld ms", OSTicksToMilliseconds(OSGetTime() - before));
                  },
                  display);
    if (result == TitleLauncher::Result::HandoffRequested) {
        return;
    }
    launchInProgress = false;
    setMusicEnabled(QuickSettings::get().music);
    gameList.setPaused(false);
    inputCooldown = 15;
    if (result != TitleLauncher::Result::ResumeMenu) {
        if (fail) return fail();
        launchFailure(id, result);
    }
}

void MainWindow::launchFailure(uint64_t id, TitleLauncher::Result result) {
    DEBUG_FUNCTION_LINE("Launch failed %016llX reason %d", id, (int) result);
    Sounds::play(Sounds::Id::Error);
    auto *info = gameList.getGameInfo(id);
    MenuActions options;
    options.detail = gridLabel(id);
    options.hint   = titleIdText(id) + "  " + (info ? storageLabel(*info) : "");
    options.add("Retry", [this, id] { OnGameLaunchSplashScreen(nullptr, id); });
    if (!info || isUsbTitle(*info) || result == TitleLauncher::Result::StorageNotReady) {
        options.add("USB status", [this, id, result] {
            openUsbStatus([this, id, result] { launchFailure(id, result); });
        });
    }
    if (!isHomebrewTitle(id)) {
        options.add("Original Wii U Menu", [this] { openOriginalMenu(); });
    }
    openListMenu(TitleLauncher::failureReason(result), std::move(options));
}
