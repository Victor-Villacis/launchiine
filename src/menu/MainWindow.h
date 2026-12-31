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
#include "MenuActions.h"
#include "QuickMenu.h"
#include "ScreenElements.h"
#include "ScreenPreference.h"
#include "SplashTransition.h"
#include "TitleCatalog.h"
#include "UsbLaunchWait.h"
#include "game/Accounts.h"
#include "game/GameList.h"
#include "game/GameProfiles.h"
#include "game/TitleLauncher.h"
#include "game/Updates.h"
#include "gui/GuiTitleBrowser.h"
#include "gui/HintBar.h"
#include "gui/Plaza.h"
#include "gui/SearchBar.h"
#include "gui/StartupFocus.h"
#include "resources/Resources.h"
#include "utils/FrameMetrics.h"
#include <future>
#include <gui/Gui.h>
#include <gui/GuiTrigger.h>
#include <memory>
#include <vector>

class CVideo;
class GameSplashScreen;
class LibraryBrowser;
class EmulatorBrowser;
class PlazaView;
class WPadInput;

class MainWindow : public sigslot::has_slots<> {
public:
    MainWindow(int32_t w, int32_t h, Accounts::Identity user);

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

    void drawDrc(CVideo *video);

    void drawTv(CVideo *video);

    void update(GuiController *controller);

    void updateEffects();

    void process(CVideo *video);
    void firstFramePresented();
    bool startUpdatesWhenReady();
    void releaseVideo();
    void resumeVideo();
    void cancelInput(int channel = 0);
    void observeWireless(WPadInput &pad);
    void systemInput() {
        usbLaunch.cancel(gameList);
        cancelInput();
        finishSplash(true);
    }
    void recordInterval(uint64_t us) {
        frameIntervals.record(us > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(us));
    }
    bool recordFrame(uint64_t us) {
        return frameMetrics.record(us > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(us));
    }

    bool isKeyboardOpen() const;
    bool acceptsGridInput() const { return !gridOpening && !dialogActive() && !isInputBlocked(); }
    bool gridInteractive() const {
        return acceptsGridInput() && (libraryGrid->resultCount() || (libraryGrid->isSearching() && hasScannedLibrary()));
    }
    bool canStartAudio() const { return !launchInProgress; }
    uint32_t uploadedIcons() const { return gameList.uploadedIcons(); }
    size_t deferredIcons() const { return gameList.deferredIcons(); }
    size_t readyTitles() const { return gameList.readyTitleCount(); }
    UsbStatus libraryStatus() const { return gameList.usbStatus(); }
    bool hasScannedLibrary() const { return gameList.usbStatus().successfulScans != 0; }

    bool isInputBlocked() const {
        return (launchInProgress && !(handoffReturned && listMenu)) || (userCheckPending && !listMenu && !accountFrame) || inputCooldown > 0;
    }

private:
#ifdef LAUNCHIINE_CEMU_STRESS
    friend class CemuStress;
#endif
    void SetupMainView(void);
    bool hidesSession() const { return userCheckPending || handoffReturned; }
    void drawContent(CVideo *video, bool onTv);
    void openViewSwitcher(MenuActions::Action back);
    void openPlazaSetup(MenuActions::Action back, bool focusScene = false);
    void openPlazaScene(MenuActions::Action back);

    void OnOpenEffectFinish(GuiElement *element);
    void retireSplash(GuiElement *element);

    SplashTransition<GameSplashScreen> splash;

    void showNotice(const std::string &message);
    void dispatch(const TitleLauncher::Plan &plan, std::optional<WiiDisplay::Option> display = {}, MenuActions::Action fail = {});
    void launchFailure(uint64_t id, TitleLauncher::Result result);

    void startTitleLoader(uint64_t last);

    //! stop the background title loader and wait for it, must happen before we leave the foreground for good
    void stopTitleLoader();

    static uint64_t loadLastTitle();

    static void saveLastTitle(uint64_t titleId);

    void finishSplash(bool interrupted);
    void verifyResumeIdentity(Accounts::Identity active);

    void OnGameLaunchSplashScreen(GuiTitleBrowser *element, uint64_t titleId);
    //! Wii games: ask for the display option first, like the Wii U Menu
    void askWiiDisplay(const TitleLauncher::Plan &plan);
    void startHomebrew(gameInfo *info);


public:
    std::function<void(bool)> setMusicEnabled = [](bool) {};

private:
    void OnGameSelectionChange(GuiTitleBrowser *element, uint64_t titleId);

    void connectGridSignals();
    GuiTitleBrowser *activeGrid() const {
        return libraryGrid;
    }

    //! current user (top right) and the user picker
    void setupUserButton();

    void openRecovery(const std::string &error = {});
    void openAccountSelect(bool allowCancel);
    void openUserCheck(bool unselected, const std::string &error = {});

    void closeAccountSelect();

    void OnUserButtonClicked(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnAccountChosen(AccountSelectFrame *frame, uint8_t slot);

    void OnAccountSelectCancelled(AccountSelectFrame *frame);

    //! Y: move a title / rename or delete a user folder
    void OnFolderMenuRequested(GuiTitleBrowser *element, uint64_t titleId);

    bool dialogActive() const;
    void openListMenu(const std::string &title, MenuActions actions, int32_t selection = 0);
    void openFolderSettings(uint64_t folder, uint64_t neighbor);
    void openFolderColors(uint64_t folder);
    void confirmDeleteFolder(uint64_t folder, uint64_t neighbor);
    void requestCatalogRefresh();
    void openLibraryTools();
    void openDashboardSettings(int32_t focus = 0);
    void confirmProfile();
    void openPlatforms(MenuActions::Action back);
    void openStatistics();
    void openGameStatistics(uint64_t id);
    void openSystemDashboard();
    void openPluginFiles();
    void openLauncherUpdates();
    void openControllerCenter(MenuActions::Action back = {});
    void openController(int channel, MenuActions::Action back);
    bool testControllerInput(const GuiController &controller);
    int testingChannel   = -2;
    std::string badgeKey = "X";
    void openDiagnostics();
    void openCoverActivity();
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

    void openSettings();
    void openQuickMenu(bool fromSettings);
    void applySearch(const std::string &filter);
    void openSearchTools(int32_t focus = 0);
    void openSearchOrder();
    void openSearchScope();
    void confirmPinnedSearch();
    void drawSearchBar(CVideo *video);
    bool handleSearchTap(int x, int y);
    void openSavedTitles(bool recent, uint64_t focus = 0);
    void openSavedTitle(bool recent, uint64_t id);
    void openContinuePlaying(GridSnapshot titles, size_t slot = 0);
    void openSuggestions(bool arrivals, uint64_t focus = 0);
    void openSavedEntry(uint64_t id, MenuActions::Action back);
    void resetStartupFocus();
    void changeFavorite(uint64_t id, MenuActions::Action done);
    void openPreferences(int32_t focus = 0);
    void confirmHistoryChange(bool disable);
    void choosePage(GridSnapshot order, int32_t group = -1);
    void jumpToId(uint64_t id);
    void jumpToPage(const std::vector<uint64_t> &order, size_t page);
    void drawHints(CVideo *video);
    bool handleGridTap(const GuiController &controller);
    void openThemes();

    //! starts the original Wii U Menu once (needs the launchiine helper plugin to come back)
    void openOriginalMenu();
    void interruptedHandoff();
    std::string requestOriginalMenu();

    void search();
    void openUniversal();
    void openGameFolders();
    void moveShelf(ShelfLayout::Move direction);
    void updateShelf(GuiController *controller, bool newTouch);
    std::optional<Shelf::Images> shelfImages;
    friend class LibraryBrowser;
    friend class EmulatorBrowser;
    void openEmulators(bool fromSearch);
    void chooseControllerProfile(std::string key, const std::string &name, MenuActions::Action back);
    void checkControllerProfile(const std::string &key, MenuActions::Action start, MenuActions::Action back);
    void beginTitleLaunch(uint64_t titleID);
    void withTitleAccess(uint64_t id, MenuActions::Action action);
    void inspectTitle(uint64_t id);
    UsbLaunchWait usbLaunch;
    GameProfiles::Store gameProfiles;
    std::unique_ptr<EmulatorBrowser> emulators;
    std::unique_ptr<LibraryBrowser> browser;
    std::function<void(bool, const std::string &)> libraryKeyboard;
    std::string libraryPrefill;

    void OnGameTitleListChanged(GameList *list);

    void OnGameTitleUpdated(gameInfo *info);

    int32_t width, height;
    Accounts::Identity sessionUser;
    bool userCheckPending = false;
    std::vector<GuiElement *> drcElements;
    std::vector<GuiElement *> tvElements;

    HintBar hints;
    SearchBar searchBar;
    QuickMenu::HintTimer hintTimer;
    QuickMenu::VisibleHints visibleHints;
    bool quickFromSettings = false;

    Plaza::Switcher views;
    // The profile badge owns this texture. Both views borrow it.
    std::unique_ptr<GuiImageData> userMiiData;
    std::unique_ptr<PlazaView> plaza;
    bool firstGridDrawn          = false;
    GuiTitleBrowser *libraryGrid = nullptr;

    GuiImage *pointerImg[4];
    bool pointerValid[4];

    GameList gameList;
    std::future<void> titleLoader;
    uint64_t sharedLaunchId = 0;
    uint64_t initialTitle   = 0;
    StartupFocus startupFocus;
    bool gridOpening                 = false;
    uint32_t displayOrderVersionSent = 0xFFFFFFFF;

    KeyboardHelper *keyboardInstance = nullptr;

    AccountSelectFrame *accountFrame = nullptr;

    MenuActions menuActions;
    FolderNameAction onFolderName;
    ListMenuFrame *listMenu = nullptr;
    //! TV: cover and description of the selected game (X puts the icon grid on the TV instead)
    class TvInfoFrame *tvInfo = nullptr;
    FrameMetrics frameMetrics, frameIntervals;
    uint64_t detailsTitle = 0;
    bool detailsDirty     = true;
    bool reportRefresh    = false;
    TitleCatalog catalog;
    void updateTvInfo(uint64_t titleId);
    int32_t pendingKeyboardFrames = 0; // open the keyboard after the A press is released
    GuiTrigger userTouchTrigger{GuiTrigger::CHANNEL_1, GuiTrigger::VPAD_TOUCH};
    GuiTrigger userWpadTrigger{GuiTrigger::CHANNEL_2 | GuiTrigger::CHANNEL_3 | GuiTrigger::CHANNEL_4 | GuiTrigger::CHANNEL_5, GuiTrigger::BUTTON_A};

    //! Like the Wii U Menu: X (or the button) puts the icon grid on the TV and the game info on
    //! the GamePad, for playing without looking at the GamePad. Remembered on the SD card.
    bool gridOnTv = false;
    void setGridOnTv(bool onTv, bool remember = true);
    void loadScreenSettings();
    void flushScreenSettings(bool leaving = false);
    ScreenPreference screenPreference;
    void setupSwapButton();
    void OnSwapButtonClicked(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);
    GuiFrame *swapTvFrame = nullptr; // TV, while the grid is there: corner bottom right
    //! the button that switches the screens, for the controller used last (X or 1), like the
    //! Wii U Menu shows next to its switch button
    GuiText *badgeText   = nullptr;
    GuiText *badgeTvText = nullptr;
    bool badgeWiiRemote  = false;
    //! controller used last: -1 GamePad, 0-3 wireless (the keyboard follows it)
    int32_t lastWpadChannel = -1;
    void setBadgeController(bool wiiRemote);
    GuiFrame *makeBadge(GuiImageData *badgeData, GuiText *&text, int32_t alignment, float x, float y);
    GuiTrigger swapTouchTrigger{GuiTrigger::CHANNEL_1, GuiTrigger::VPAD_TOUCH};
    ScreenElements::Children<GuiElement, GuiImageData, Resources> children;
    bool launchInProgress  = false;
    bool handoffReturned   = false;
    uint32_t inputCooldown = 0;
};

#endif //_MAIN_WINDOW_H_
