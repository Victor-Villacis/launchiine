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
#pragma once

#include "gui/DashboardView.h"
#include "gui/GameIcon.h"
#include "gui/GamePicker.h"
#include "gui/GuiDragListener.h"
#include "gui/GuiTitleBrowser.h"
#include "gui/PickerIndex.h"
#include "utils/AsyncExecutor.h"
#include "utils/logger.h"
#include <gui/GuiParticleImage.h>
#include <map>

class GuiIconGrid : public GuiTitleBrowser, public sigslot::has_slots<> {
public:
    GuiIconGrid(int32_t w, int32_t h, uint64_t selectedTitleId);

    virtual ~GuiIconGrid();
    void setCatalog(const TitleCatalog *source) { catalog = source; }

    uint32_t pageCount() const override { return layout.pageCount(); }
    bool canShowHints() override {
        return selectedGame && selectedSlot >= 0 && !messageShown && !noticeShown && !folderBarVisible && !isSearching() && !currentFolder;
    }
    void activateSelection() override;
    void jumpTo(uint64_t id) override;
    void setSelectedGame(uint64_t idx);

    uint64_t getSelectedGame(void);

    void update(GuiController *t);

    void draw(CVideo *pVideo);

    void process();
    //! GuiFrame::setVisible shows every child again: hide the folder bar again outside folders
    void setVisible(bool v);
    uint64_t getCurrentFolder() override {
        return currentFolder;
    }

    void OnGameTitleListUpdated(GameList *list);


    void OnGameTitleUpdated(gameInfo *info);

    void OnGameTitleAdded(gameInfo *info);

    void setFilter(const std::string &filter) override;

    const std::string &filterText() const override { return filterLabel; }
    const std::string &searchNotice() const override { return messageText; }
    size_t resultCount() const override { return layout.ids().size(); }
    int resultPosition() const override { return selectedSlot; }
    SearchUi::Order resultOrder() const override { return order; }
    void setResultOrder(SearchUi::Order value) override;
    void anchorSearch() override { searchFocus.followFirst = false; }

    bool isSearching() override {
        return !query.text.empty();
    }

    void openFolder(uint64_t folder) override;

    void refreshFolders(const std::vector<uint64_t> &preferred = {}) override;

    uint64_t neighborOf(uint64_t titleId) override;

    void showMessage(const std::string &message) override {
        setTitleText(message);
    }

    std::vector<uint64_t> getDisplayOrder() override {
        return layout.ids();
    }

    uint32_t getDisplayOrderVersion() override {
        return displayOrderVersion;
    }

private:
    //! Compact view shared by rendering, navigation, activation and icon prefetch.
    GamePicker::Layout layout;
    const TitleCatalog *catalog = nullptr;
    Dashboard::Rows rows;
    Dashboard::View dashboard;
    QuickSettings::State previousPrefs;
    bool inRows() const {
        return previousPrefs.layout == QuickSettings::Layout::Rows && currentFolder == 0 && query.text.empty();
    }
    bool inCovers() const { return previousPrefs.layout == QuickSettings::Layout::Covers; }
    void placeRows();

    bool rebuildLayout();
    void navigate(GamePicker::Move direction);

    //! The render thread rebuilds the index once for a batch of name changes.
    GamePicker::Index library;
    void rebuildIndex();

    void setTitleText(const std::string &text);

    bool indexDirty              = false;
    bool matchesDirty            = false;
    uint32_t displayOrderVersion = 0;

    //! folder whose content is shown, 0 for the main grid
    uint64_t currentFolder = 0;
    std::map<uint64_t, gameInfo *> folderInfos;      // fixed and user folders
    std::map<uint32_t, GuiImageData *> folderImages; // by color

    //! create / rename / remove the folder icons to match Folders
    void setupFolders();

    //! after the folder content changed: valid selection, page and redraw
    void afterFolderChange(uint64_t preferredSelection, const std::vector<uint64_t> &alternatives = {});

    void OnBackClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnFolderMenuClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    GamePicker::Query query;
    SearchUi::Focus searchFocus;
    SearchUi::Order order = SearchUi::Order::Best;
    std::string filterLabel;
    uint64_t beforeSearch = 0;

    static const int32_t MAX_ROWS = GamePicker::ROWS;
    static const int32_t MAX_COLS = GamePicker::COLS;
    //! distance between two pages: a bit more than 5 columns, so the neighbouring pages
    //! peek in at the screen edges like in the Wii U Menu
    static const int32_t PAGE_STRIDE = MAX_COLS * 192 + 30;

    GuiImageData *backgroundData = nullptr;
    GuiImage *backgroundImage    = nullptr;
    GuiParticleImage particleBgImage;
    //! translucent wash in the open folder's color, like the Wii U Menu
    GuiImage folderTint;
    float folderTintAlpha  = 0.0f;
    uint64_t folderTintFor = 0;


    GuiText gameTitle;
    GuiText updateNotice;  // "Update available" under the selected title
    GuiText bubbleText;    // name of the selected title, in the bubble
    GuiText folderBarText; // inside a folder: its name (or a message) in the bottom bar
    GuiTrigger touchTrigger;
    GuiTrigger wpadTouchTrigger;
    GuiTrigger leftTrigger;
    GuiTrigger rightTrigger;
    GuiTrigger downTrigger;
    GuiTrigger upTrigger;
    GuiTrigger buttonATrigger;
    GuiTrigger buttonLTrigger;
    GuiTrigger buttonRTrigger;
    GuiTrigger buttonBTrigger;
    GuiTrigger buttonYTrigger;
    GuiButton backButton;
    GuiButton folderMenuButton;
    GuiButton leftButton;
    GuiButton rightButton;
    GuiButton downButton;
    GuiButton upButton;
    GuiButton launchButton;

    GuiImageData *arrowRightImageData;
    GuiImageData *arrowLeftImageData;
    GuiImage arrowRightImage;
    GuiImage arrowLeftImage;
    GuiButton arrowRightButton;
    GuiButton arrowLeftButton;

    GuiImageData noIcon;
    GuiImageData emptyIcon;

    void OnLeftArrowClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnRightArrowClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnLeftClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnRightClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnDownClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnUpClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnLaunchClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void OnGameButtonClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    void updateButtonPositions();

    int32_t curPage                 = 0;
    GuiImageData *pageDotData       = nullptr;
    GuiImageData *pageDotActiveData = nullptr;
    GuiImage *pageDot               = nullptr;
    GuiImage *pageDotActive         = nullptr;
    void drawPageDots(CVideo *pVideo);
    uint64_t selectedGame = 0;
    int32_t selectedSlot  = -1;
    int32_t currentLeftPosition;
    int32_t targetLeftPosition;
    bool bUpdatePositions = false;

    class GameInfoContainer {
    public:
        GameInfoContainer(GuiButton *button, GameIcon *image, gameInfo *info) {
            this->image  = image;
            this->info   = info;
            this->button = button;
        }

        ~GameInfoContainer() {
            if (button != nullptr) {
                AsyncExecutor::pushForDelete(button);
            }
            if (image != nullptr) {
                AsyncExecutor::pushForDelete(image);
            }
            if (badge != nullptr) {
                AsyncExecutor::pushForDelete(badge);
            }
        }

        bool refreshNames();
        GamePicker::Rank rank = GamePicker::Rank::None;
        GamePicker::Rank score(const GamePicker::Query &q) const {
            return q.rank(sortName, info->titleId, info->productCode, tags, searchName);
        }

        void updateImageData() {
            if (image != nullptr && info != nullptr && info->imageData != nullptr) {
                image->setImageData(info->imageData);
            }
        }

        GameIcon *image;
        gameInfo *info;
        GuiButton *button;
        std::string searchName, tags;
        std::string sortName;
        GuiImage *badge = nullptr; // "update available", drawn as the button icon
    };

    //! inside a folder, like the Wii U Menu: name bar, wrench (folder settings) and back tab
    GuiImageData *folderBarData    = nullptr;
    GuiImageData *folderWrenchData = nullptr;
    GuiImageData *folderBackData   = nullptr;
    GuiImage *folderBarImage       = nullptr;
    GuiImage *folderWrenchImage    = nullptr;
    GuiImage *folderBackImage      = nullptr;
    GuiButton *folderWrenchButton  = nullptr;
    GuiButton *folderBackButton    = nullptr;
    std::string messageText;
    std::string folderBarShown;
    bool folderBarVisible = true;
    bool searchBarShown   = false;
    void applyFolderBar(bool inFolder, bool searching);
    void OnFolderWrenchClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger);

    //! folder names on the folder icons and the update badges; drawn on top of the icons
    //! (2D elements behind the icons' depth would be hidden)
    std::map<uint64_t, GuiText *> folderLabels;
    void drawIconOverlays(CVideo *pVideo);

    //! name bubble above (top row: below) the selected icon, like the Wii U Menu
    void drawNameBubble(CVideo *pVideo);
    GuiImageData *bubbleData[5] = {};
    GuiImage *bubbleLeft        = nullptr;
    GuiImage *bubbleMid         = nullptr;
    GuiImage *bubbleRight       = nullptr;
    GuiImage *bubblePtrDown     = nullptr;
    GuiImage *bubblePtrUp       = nullptr;
    std::string bubbleName;      // what the bubble should show
    std::string bubbleShownName; // what bubbleText holds

    //! shows or hides the update badge of a title, render thread
    void setUpdateBadge(GameInfoContainer *container, bool show);

    GuiImageData *updateBadgeData = nullptr;
    uint32_t updatesSeen          = 0;
    bool noticeShown              = false;
    bool messageShown             = false;

    std::recursive_mutex containerMutex;
    std::map<uint64_t, GameInfoContainer *> gameInfoContainers;
    std::vector<uint64_t> visibleTitles;

    std::vector<GuiImage *> emptyIcons;
    std::vector<GuiButton *> emptyButtons;
};
