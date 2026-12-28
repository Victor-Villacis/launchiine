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
#ifndef _MAIN_WINDOW_H_
#define _MAIN_WINDOW_H_

#include "AccountSelectFrame.h"
#include "KeyboardHelper.h"
#include "ListMenuFrame.h"
#include "MainDrcButtonsFrame.h"
#include "MenuActions.h"
#include "TitleCatalog.h"
#include "game/Accounts.h"
#include "game/GameList.h"
#include "game/TitleLauncher.h"
#include "game/Updates.h"
#include "gui/GuiTitleBrowser.h"
#include <future>
#include <gui/Gui.h>
#include <memory>
#include <vector>

class CVideo;

class MainWindow : public sigslot::has_slots<> {
public:
    MainWindow(int32_t w, int32_t h);

    virtual ~MainWindow();

    void appendTv(GuiElement *e) {
        if (!e)
            return;

        removeTv(e);
        tvElements.push_back(e);
    }

    void appendDrc(GuiElement *e) {
        if (!e)
            return;

        removeDrc(e);
        drcElements.push_back(e);
    }

    void append(GuiElement *e) {
        appendTv(e);
        appendDrc(e);
    }

    void insertTv(uint32_t pos, GuiElement *e) {
        if (!e)
            return;

        removeTv(e);
        tvElements.insert(tvElements.begin() + pos, e);
    }

    void insertDrc(uint32_t pos, GuiElement *e) {
        if (!e)
            return;

        removeDrc(e);
        drcElements.insert(drcElements.begin() + pos, e);
    }

    void insert(uint32_t pos, GuiElement *e) {
        insertTv(pos, e);
        insertDrc(pos, e);
    }

    void removeTv(GuiElement *e) {
        for (uint32_t i = 0; i < tvElements.size(); ++i) {
            if (e == tvElements[i]) {
                tvElements.erase(tvElements.begin() + i);
                break;
            }
        }
    }

    void removeDrc(GuiElement *e) {
        for (uint32_t i = 0; i < drcElements.size(); ++i) {
            if (e == drcElements[i]) {
                drcElements.erase(drcElements.begin() + i);
                break;
            }
        }
    }

    void remove(GuiElement *e) {
        removeTv(e);
        removeDrc(e);
    }

    void removeAll() {
        tvElements.clear();
        drcElements.clear();
    }

    void drawDrc(CVideo *video);

    void drawTv(CVideo *video);

    void update(GuiController *controller);

    void updateEffects();

    void process();

    bool isKeyboardOpen() const;

    bool isInputBlocked() const {
        return launchInProgress || inputCooldown > 0;
    }

    void lockGUI() {
        guiMutex.lock();
    }

    void unlockGUI() {
        guiMutex.unlock();
    }

private:
    void SetupMainView(void);

    void OnOpenEffectFinish(GuiElement *element);

    void OnCloseEffectFinish(GuiElement *element);

    void showNotice(const std::string &message);
    void dispatch(const TitleLauncher::Plan &plan, std::optional<WiiDisplay::Option> display = {});
    void launchFailure(uint64_t id, TitleLauncher::Result result);

    //! stop the background title loader and wait for it, must happen before we leave the foreground for good
    void stopTitleLoader();

    static uint64_t loadLastTitle();

    static void saveLastTitle(uint64_t titleId);

    void OnGameLaunchSplashScreenFinished(GuiElement *element, gameInfo *info, bool launchGame);

    void OnGameLaunchSplashScreen(GuiTitleBrowser *element, uint64_t titleId);
    //! Wii games: ask for the display option first, like the Wii U Menu
    void askWiiDisplay(const TitleLauncher::Plan &plan);
    void startHomebrew(gameInfo *info);


public:
    //! set by the Application: fades out the menu music
    std::function<void()> stopMusic = [] {};

private:
    void OnGameSelectionChange(GuiTitleBrowser *element, uint64_t titleId);

    void connectGridSignals();
    GuiTitleBrowser *activeGrid() const {
        return gridOnTv ? currentTvFrame : currentDrcFrame;
    }

    //! current user (top right) and the user picker
    void setupUserButton();

    void openAccountSelect(bool allowCancel);

    void closeAccountSelect();

    void OnUserButtonClicked(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnAccountChosen(AccountSelectFrame *frame, uint8_t slot);

    void OnAccountSelectCancelled(AccountSelectFrame *frame);

    void OnFolderOpened(GuiTitleBrowser *element, uint64_t folder);

    void OnFolderMembershipChanged(GuiTitleBrowser *element);

    void OnSearchCleared(GuiTitleBrowser *element);

    //! Y: move a title / rename or delete a user folder
    void OnFolderMenuRequested(GuiTitleBrowser *element, uint64_t titleId);

    bool dialogActive() const;
    void openListMenu(const std::string &title, MenuActions actions, int32_t selection = 0);
    void openFolderSettings(uint64_t folder, uint64_t neighbor);
    void openFolderColors(uint64_t folder);
    void confirmDeleteFolder(uint64_t folder, uint64_t neighbor);
    void requestCatalogRefresh();
    void openLibraryTools();
    void openArrange();
    using GridSnapshot = std::shared_ptr<const std::vector<uint64_t>>;
    void chooseGridPage(uint64_t folder, uint64_t id, GridSnapshot order, int32_t page = -1);
    void chooseGridSlot(uint64_t folder, uint64_t id, GridSnapshot order, size_t first);
    void openUsbStatus(MenuActions::Action back);
    void openApplets();
    void openUsers();
    void openUserGuide(bool add);
    void openUpdates();
    void reviewUpdates(uint64_t selected = 0);
    void openUpdateDetail(uint64_t id);
    void addDownloads(MenuActions &menu);
    std::string gridLabel(uint64_t id);
    void returnToSettings();

    void closeListMenu();

    void OnListMenuChosen(ListMenuFrame *menu, int32_t index);

    void OnListMenuCancelled(ListMenuFrame *menu);

    void moveTitle(uint64_t titleId, uint64_t folder, uint64_t neighbor);

    //! refresh both screens and select the first visible of preferred
    void refreshFolderViews(const std::vector<uint64_t> &preferred, const std::string &message);

    using FolderNameAction = std::function<void(const std::string &)>;
    void requestFolderName(FolderNameAction action);
    void processKeyboard();

    void openTextKeyboard(int32_t maxTextLength);

    void OnSettingsButtonClicked(GuiElement *element);
    void switchTheme();

    void openSystemSettings();
    //! starts the original Wii U Menu once (needs the launchiine helper plugin to come back)
    void openOriginalMenu();

    void OnLayoutSwitchClicked(GuiElement *element);

    void OnLayoutSwitchEffectFinish(GuiElement *element);

    void OnGameListFilterButtonClicked(GuiElement *element);

    void OnGameTitleListChanged(GameList *list);

    void OnGameTitleUpdated(gameInfo *info);

    void OnGameTitleAdded(gameInfo *info);

    int32_t width, height;
    std::vector<GuiElement *> drcElements;
    std::vector<GuiElement *> tvElements;

    GuiSound *gameClickSound;

    MainDrcButtonsFrame *mainSwitchButtonFrame;

    GuiTitleBrowser *currentTvFrame;
    GuiTitleBrowser *currentDrcFrame;

    GuiImageData *pointerImgData[4];
    GuiImage *pointerImg[4];
    bool pointerValid[4];

    GameList gameList;
    std::future<void> titleLoader;
    uint64_t startTitle              = 0;
    uint32_t displayOrderVersionSent = 0xFFFFFFFF;

    std::recursive_mutex guiMutex;
    KeyboardHelper *keyboardInstance = nullptr;

    AccountSelectFrame *accountFrame = nullptr;

    MenuActions menuActions;
    FolderNameAction onFolderName;
    ListMenuFrame *listMenu = nullptr;
    //! TV: cover and description of the selected game (X puts the icon grid on the TV instead)
    class TvInfoFrame *tvInfo = nullptr;
    bool tvInfoEnabled        = true;
    bool reportRefresh        = false;
    TitleCatalog catalog;
    void updateTvInfo(uint64_t titleId);
    int32_t pendingKeyboardFrames = 0; // open the keyboard after the A press is released
    GuiFrame *userFrame           = nullptr;
    GuiButton *userButton         = nullptr;
    GuiImageData *userMiiData     = nullptr;
    GuiImage *userMiiImage        = nullptr;
    GuiImageData *userFrameData   = nullptr;
    GuiImage *userFrameImage      = nullptr;
    GuiImageData *onlineBadgeData = nullptr;
    GuiImage *onlineBadgeImage    = nullptr;
    GuiTrigger userTouchTrigger{GuiTrigger::CHANNEL_1, GuiTrigger::VPAD_TOUCH};
    GuiTrigger userWpadTrigger{GuiTrigger::CHANNEL_2 | GuiTrigger::CHANNEL_3 | GuiTrigger::CHANNEL_4 | GuiTrigger::CHANNEL_5, GuiTrigger::BUTTON_A};
    GuiTrigger userXTrigger{GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_X, true};

    //! Like the Wii U Menu: X (or the button) puts the icon grid on the TV and the game info on
    //! the GamePad, for playing without looking at the GamePad. Remembered on the SD card.
    bool gridOnTv = false;
    void setGridOnTv(bool onTv);
    void loadScreenSettings();
    void saveScreenSettings();
    void setupSwapButton();
    void OnSwapButtonClicked(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);
    GuiFrame *swapFrame      = nullptr; // GamePad: round button top right
    GuiButton *swapButton    = nullptr;
    GuiImageData *swapData   = nullptr;
    GuiImage *swapImage      = nullptr;
    GuiFrame *swapTvFrame    = nullptr; // TV, while the grid is there: corner bottom right
    GuiImageData *swapTvData = nullptr;
    GuiImage *swapTvImage    = nullptr;
    //! the button that switches the screens, for the controller used last (X or 1), like the
    //! Wii U Menu shows next to its switch button
    GuiImageData *badgeData = nullptr;
    GuiImage *badgeImage    = nullptr;
    GuiImage *badgeTvImage  = nullptr;
    GuiText *badgeText      = nullptr;
    GuiText *badgeTvText    = nullptr;
    bool badgeWiiRemote     = false;
    //! controller used last: -1 GamePad, 0-3 wireless (the keyboard follows it)
    int32_t lastWpadChannel = -1;
    void setBadgeController(bool wiiRemote);
    GuiFrame *makeBadge(GuiImage *&image, GuiText *&text, int32_t alignment, float x, float y);
    std::vector<GuiFrame *> badgeFrames;
    GuiTrigger swapTouchTrigger{GuiTrigger::CHANNEL_1, GuiTrigger::VPAD_TOUCH};
    bool launchInProgress  = false;
    uint32_t inputCooldown = 0;
};

#endif //_MAIN_WINDOW_H_
