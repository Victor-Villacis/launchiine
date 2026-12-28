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
#include "common/common.h"
#include "game/Folders.h"
#include "game/GridOrder.h"
#include "game/QuickSettings.h"
#include "game/SearchTags.h"
#include "game/Sounds.h"
#include "game/Theme.h"
#include "game/Updates.h"
#include "gui/GameIcon.h"
#include "gui/PageDots.h"
#include "resources/Resources.h"
#include "utils/logger.h"
#include <algorithm>
#include <coreinit/cache.h>
#include <gui/GuiController.h>
#include <gui/GuiIconGrid.h>
#include <gui/video/CVideo.h>
#include <map>
#include <set>

GuiIconGrid::GuiIconGrid(int32_t w, int32_t h, uint64_t GameIndex)
    : GuiTitleBrowser(w, h),
      particleBgImage(w, h, 50, 60.0f, 90.0f, 0.6f, 1.0f), folderTint(w, h, (GX2Color){0, 0, 0, 255}), gameTitle((char *) nullptr, 52, Theme::textStrong()), updateNotice((char *) nullptr, 26, Theme::updateText()), bubbleText((char *) nullptr, 34, Theme::text()), folderBarText((char *) nullptr, 30, Theme::text()),
      touchTrigger(GuiTrigger::CHANNEL_1, GuiTrigger::VPAD_TOUCH),
      wpadTouchTrigger(GuiTrigger::CHANNEL_2 | GuiTrigger::CHANNEL_3 | GuiTrigger::CHANNEL_4 | GuiTrigger::CHANNEL_5, GuiTrigger::BUTTON_A),
      leftTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_LEFT | GuiTrigger::STICK_L_LEFT, true),
      rightTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_RIGHT | GuiTrigger::STICK_L_RIGHT, true),
      downTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_DOWN | GuiTrigger::STICK_L_DOWN, true), upTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_UP | GuiTrigger::STICK_L_UP, true),
      buttonATrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_A, true), buttonLTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_L, true),
      buttonRTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_R, true),
      buttonBTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_B, true),
      buttonYTrigger(GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_Y, true),
      backButton(w, h), folderMenuButton(w, h), leftButton(w, h), rightButton(w, h), downButton(w, h), upButton(w, h), launchButton(w, h),
      arrowRightImageData(Resources::GetImageData("rightArrow.png")), arrowLeftImageData(Resources::GetImageData("leftArrow.png")), arrowRightImage(arrowRightImageData),
      arrowLeftImage(arrowLeftImageData), arrowRightButton(arrowRightImage.getWidth() / 1.5f, arrowRightImage.getHeight() / 1.5f), arrowLeftButton(arrowLeftImage.getWidth() / 1.5f, arrowLeftImage.getHeight() / 1.5f),
      noIcon(Resources::GetFile("noGameIcon.png"), Resources::GetFileSize("noGameIcon.png"), GX2_TEX_CLAMP_MODE_MIRROR),
      emptyIcon(Resources::GetFile("iconEmpty.png"), Resources::GetFileSize("iconEmpty.png"), GX2_TEX_CLAMP_MODE_MIRROR) {

    //! Fill the same viewport with either the classic surface or an illustrated scene.
    backgroundData  = Resources::GetImageData("background.png");
    backgroundImage = new GuiImage(backgroundData);
    backgroundImage->setScaleX((float) w / backgroundImage->getWidth());
    backgroundImage->setScaleY((float) h / backgroundImage->getHeight());
    backgroundImage->setParent(this);
    particleBgImage.setParent(this);
    //! grey-blue bubbles, the default white ones are invisible on the light background
    particleBgImage.setColorIntensity(Theme::particles());
    folderTint.setParent(this);
    folderTint.setAlpha(0.0f);
    previousPrefs = QuickSettings::get();
    //! GameIndex is the title id to select once the list is loaded
    setSelectedGame(GameIndex);
    targetLeftPosition  = 0;
    currentLeftPosition = 0;

    leftButton.setTrigger(&leftTrigger);
    leftButton.clicked.connect(this, &GuiIconGrid::OnLeftClick);
    this->append(&leftButton);

    rightButton.setTrigger(&rightTrigger);
    rightButton.clicked.connect(this, &GuiIconGrid::OnRightClick);
    this->append(&rightButton);

    downButton.setTrigger(&downTrigger);
    downButton.clicked.connect(this, &GuiIconGrid::OnDownClick);
    this->append(&downButton);

    upButton.setTrigger(&upTrigger);
    upButton.clicked.connect(this, &GuiIconGrid::OnUpClick);
    this->append(&upButton);

    launchButton.setTrigger(&buttonATrigger);
    launchButton.clicked.connect(this, &GuiIconGrid::OnLaunchClick);
    this->append(&launchButton);

    backButton.setTrigger(&buttonBTrigger);
    backButton.clicked.connect(this, &GuiIconGrid::OnBackClick);
    this->append(&backButton);

    folderMenuButton.setTrigger(&buttonYTrigger);
    folderMenuButton.clicked.connect(this, &GuiIconGrid::OnFolderMenuClick);
    this->append(&folderMenuButton);

    //! the arrow textures are 1.5x for 1080p
    arrowLeftImage.setScale(1.0f / 1.5f);
    arrowRightImage.setScale(1.0f / 1.5f);
    arrowLeftButton.setImage(&arrowLeftImage);
    arrowLeftButton.setEffectGrow();
    arrowLeftButton.setPosition(6, 0);
    arrowLeftButton.setAlignment(ALIGN_LEFT | ALIGN_MIDDLE);
    arrowLeftButton.setTrigger(&touchTrigger);
    arrowLeftButton.setTrigger(&wpadTouchTrigger);
    arrowLeftButton.setTrigger(&buttonLTrigger);
    arrowLeftButton.clicked.connect(this, &GuiIconGrid::OnLeftArrowClick);

    append(&arrowLeftButton);

    arrowRightButton.setImage(&arrowRightImage);
    arrowRightButton.setEffectGrow();
    arrowRightButton.setPosition(-6, 0);
    arrowRightButton.setAlignment(ALIGN_RIGHT | ALIGN_MIDDLE);
    arrowRightButton.setTrigger(&touchTrigger);
    arrowRightButton.setTrigger(&wpadTouchTrigger);
    arrowRightButton.setTrigger(&buttonRTrigger);
    arrowRightButton.clicked.connect(this, &GuiIconGrid::OnRightArrowClick);
    append(&arrowRightButton);

    // while scrolling up to 4 pages are on screen (2 full ones and the 2 peeking in)
    for (int i = 0; i < MAX_COLS * MAX_ROWS * 4; i++) {
        GameIcon *image = new GameIcon(&emptyIcon);
        emptyIcons.push_back(image);
        GuiButton *button = new GuiButton(emptyIcon.getWidth(), emptyIcon.getHeight());
        button->setImage(image);
        button->setPosition(0, 0);
        //button->setEffectGrow();
        button->setTrigger(&touchTrigger);
        emptyButtons.push_back(button);
    }

    gameTitle.setPosition(0, -292);
    setTitleText("");
    append(&gameTitle);

    //! name bubble pieces, the textures are 1.5x for 1080p
    const char *bubbleFiles[5] = {"bubbleLeft.png", "bubbleMid.png", "bubbleRight.png", "bubblePointerDown.png", "bubblePointerUp.png"};
    GuiImage **bubbleImages[5] = {&bubbleLeft, &bubbleMid, &bubbleRight, &bubblePtrDown, &bubblePtrUp};
    for (int i = 0; i < 5; i++) {
        bubbleData[i]    = Resources::GetImageData(bubbleFiles[i]);
        *bubbleImages[i] = new GuiImage(bubbleData[i]);
        (*bubbleImages[i])->setParent(this);
        (*bubbleImages[i])->setScale(1.0f / 1.5f);
    }
    pageDotData       = Resources::GetImageData("pageDot.png");
    pageDotActiveData = Resources::GetImageData("pageDotActive.png");
    pageDot           = new GuiImage(pageDotData);
    pageDotActive     = new GuiImage(pageDotActiveData);
    for (auto *dot : {pageDot, pageDotActive}) {
        dot->setParent(this);
        dot->setScale(1.0f / 1.5f);
    }

    //! folder bar (textures 1.5x)
    folderBarData     = Resources::GetImageData("folderBar.png");
    folderWrenchData  = Resources::GetImageData("folderWrench.png");
    folderBackData    = Resources::GetImageData("folderBack.png");
    folderBarImage    = new GuiImage(folderBarData);
    folderWrenchImage = new GuiImage(folderWrenchData);
    folderBackImage   = new GuiImage(folderBackData);
    for (auto *image : {folderBarImage, folderWrenchImage, folderBackImage}) {
        image->setScale(1.0f / 1.5f);
    }
    constexpr float FOLDER_BAR_Y = -292.0f;
    folderBarImage->setPosition(0, FOLDER_BAR_Y);
    folderBarText.setPosition(0, FOLDER_BAR_Y);
    folderBarText.setMaxWidth(540, GuiText::DOTTED);
    append(folderBarImage);
    append(&folderBarText);

    folderWrenchButton = new GuiButton(folderWrenchImage->getWidth() / 1.5f, folderWrenchImage->getHeight() / 1.5f);
    folderWrenchButton->setImage(folderWrenchImage);
    folderWrenchButton->setPosition(360, FOLDER_BAR_Y);
    folderWrenchButton->setTrigger(&touchTrigger);
    folderWrenchButton->setTrigger(&wpadTouchTrigger);
    folderWrenchButton->setEffectGrow();
    folderWrenchButton->clicked.connect(this, &GuiIconGrid::OnFolderWrenchClick);
    append(folderWrenchButton);

    folderBackButton = new GuiButton(folderBackImage->getWidth() / 1.5f, folderBackImage->getHeight() / 1.5f);
    folderBackButton->setImage(folderBackImage);
    folderBackButton->setAlignment(ALIGN_LEFT | ALIGN_BOTTOM);
    folderBackButton->setTrigger(&touchTrigger);
    folderBackButton->setTrigger(&wpadTouchTrigger);
    folderBackButton->clicked.connect(this, &GuiIconGrid::OnBackClick);
    append(folderBackButton);

    bubbleText.setParent(this);
    bubbleText.setMaxWidth(700, GuiText::DOTTED);

    updateBadgeData = Resources::GetImageData("updateBadge.png");
    updateNotice.setPosition(0, -294);
    updateNotice.setText("");
    append(&updateNotice);
}

GuiIconGrid::~GuiIconGrid() {
    {
        std::lock_guard<std::recursive_mutex> guard(containerMutex);
        for (auto const &x : gameInfoContainers) {
            remove(x.second->button);
            delete x.second;
        }
        gameInfoContainers.clear();
    }

    for (auto const &x : emptyButtons) {
        delete x;
    }

    for (auto const &x : emptyIcons) {
        delete x;
    }

    emptyButtons.clear();
    emptyIcons.clear();

    for (auto &x : folderInfos) {
        delete x.second;
    }
    folderInfos.clear();
    for (auto &x : folderImages) {
        delete x.second;
    }
    folderImages.clear();

    Resources::RemoveImageData(updateBadgeData);
    delete backgroundImage;
    Resources::RemoveImageData(backgroundData);
    delete bubbleLeft;
    delete bubbleMid;
    delete bubbleRight;
    delete bubblePtrDown;
    delete bubblePtrUp;
    for (auto *data : bubbleData) {
        Resources::RemoveImageData(data);
    }
    remove(folderBarImage);
    remove(&folderBarText);
    remove(folderWrenchButton);
    remove(folderBackButton);
    delete folderWrenchButton;
    delete folderBackButton;
    delete folderBarImage;
    delete folderWrenchImage;
    delete folderBackImage;
    Resources::RemoveImageData(folderBarData);
    Resources::RemoveImageData(folderWrenchData);
    Resources::RemoveImageData(folderBackData);
    for (auto &x : folderLabels) {
        delete x.second;
    }
    folderLabels.clear();
    delete pageDot;
    delete pageDotActive;
    Resources::RemoveImageData(pageDotData);
    Resources::RemoveImageData(pageDotActiveData);
}

void GuiIconGrid::setupFolders() {
    std::vector<Folders::UserFolder> wanted = {{Folders::FOLDER_SYSTEM, Folders::folderName(Folders::FOLDER_SYSTEM)},
                                               {Folders::FOLDER_HOMEBREW, Folders::folderName(Folders::FOLDER_HOMEBREW)}};
    if (GridOrder::automatic()) {
        wanted.push_back({Folders::FOLDER_USB, Folders::folderName(Folders::FOLDER_USB)});
        wanted.push_back({Folders::FOLDER_CONSOLE, Folders::folderName(Folders::FOLDER_CONSOLE)});
    }
    for (auto &folder : Folders::userFolders()) {
        wanted.push_back(folder);
    }

    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    //! folders that were deleted
    for (auto it = folderInfos.begin(); it != folderInfos.end();) {
        if (std::any_of(wanted.begin(), wanted.end(), [id = it->first](const auto &folder) { return folder.id == id; })) {
            ++it;
            continue;
        }
        DEBUG_FUNCTION_LINE("Removing folder icon %016llX", it->first);
        auto container = gameInfoContainers.find(it->first);
        if (container != gameInfoContainers.end()) {
            remove(container->second->button);
            delete container->second;
            gameInfoContainers.erase(container);
        }
        if (currentFolder == it->first) {
            currentFolder = 0;
        }
        auto label = folderLabels.find(it->first);
        if (label != folderLabels.end()) {
            AsyncExecutor::pushForDelete(label->second);
            folderLabels.erase(label);
        }
        delete it->second;
        it               = folderInfos.erase(it);
        indexDirty       = true;
        bUpdatePositions = true;
    }

    for (auto &folder : wanted) {
        uint32_t color       = Folders::folderColor(folder.id);
        GuiImageData *&image = folderImages[color];
        if (image == nullptr) {
            auto tga = Folders::makeFolderIconTga(color);
            image    = new GuiImageData(tga.data(), tga.size(), GX2_TEX_CLAMP_MODE_MIRROR);
        }
        gameInfo *&info = folderInfos[folder.id];
        if (info == nullptr) {
            info          = new gameInfo{};
            info->titleId = folder.id;
            info->appType = (MCPAppType) 0;
        }
        info->name      = folder.name;
        info->imageData = image;

        GuiText *&label = folderLabels[folder.id];
        if (label == nullptr) {
            //! dark text with a white halo, readable on the light squares
            label = new GuiText((char *) nullptr, 24, Theme::isDark() ? Theme::textStrong() : glm::vec4(0.12f, 0.14f, 0.16f, 1.0f));
            label->setParent(this);
            label->setMaxWidth(118, GuiText::DOTTED);
            label->setBlurGlowColor(6.0f, Theme::labelGlow());
        }
        label->setText(folder.name.c_str());

        auto existing = gameInfoContainers.find(folder.id);
        if (existing == gameInfoContainers.end()) {
            OnGameTitleAdded(info);
        } else {
            existing->second->updateImageData(); // the color may have changed
            if (existing->second->refreshNames()) {
                indexDirty = true;
            }
        }
    }
}

void GuiIconGrid::afterFolderChange(uint64_t preferredSelection, const std::vector<uint64_t> &alternatives) {
    if (indexDirty) {
        rebuildIndex();
    }
    //! a folder that became empty closes
    if (currentFolder != 0 && !library.hasTitles(currentFolder)) {
        preferredSelection = currentFolder;
        currentFolder      = 0;
    }
    rebuildLayout();
    bUpdatePositions = true;
    setSelectedGame(layout.chooseFrom(alternatives, preferredSelection));
    gameSelectionChanged(this, selectedGame);
}

void GuiIconGrid::openFolder(uint64_t folder) {
    if (folder == currentFolder) {
        return;
    }
    uint64_t previous = currentFolder;
    currentFolder     = folder;
    //! entering: first title of the folder; leaving: the folder icon
    afterFolderChange(folder != 0 ? 0 : previous);
}

void GuiIconGrid::refreshFolders(const std::vector<uint64_t> &preferred) {
    setupFolders();
    folderTintFor = 0; // pick up a changed folder color
    rebuildIndex();    // a move can change membership without changing any names

    //! When moving the last title out, try to keep that title selected.
    if (currentFolder != 0 && !library.hasTitles(currentFolder)) {
        currentFolder = 0;
    }
    afterFolderChange(selectedGame, preferred);
}

uint64_t GuiIconGrid::neighborOf(uint64_t titleId) {
    return layout.neighborOf(titleId);
}

void GuiIconGrid::OnBackClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    if (isSearching()) {
        // The folder tab is hidden in search but can still receive touches.
        if (button == folderBackButton) return;
        Sounds::play(Sounds::Id::Back);
        setFilter("");
        searchCleared(this);
        gameSelectionChanged(this, selectedGame);
        return;
    }
    if (currentFolder == 0) {
        return;
    }
    Sounds::play(Sounds::Id::Back);
    openFolder(0);
    folderOpened(this, 0);
}

void GuiIconGrid::OnFolderMenuClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    uint64_t titleId = selectedGame;
    if (titleId == 0) {
        return;
    }
    folderMenuRequested(this, titleId);
}

void GuiIconGrid::OnFolderWrenchClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    if (currentFolder != 0) {
        folderMenuRequested(this, currentFolder);
    }
}

//! full name for the title bar, line breaks of the two line long name become spaces.
//! Falls back to the short name.
static std::string displayName(const gameInfo *info) {
    std::string result;
    for (char c : info->longName) {
        if (c == '\n' || c == '\r' || c == '\t') {
            c = ' ';
        }
        if (c == ' ' && (result.empty() || result.back() == ' ')) {
            continue;
        }
        result += c;
    }
    while (!result.empty() && result.back() == ' ') {
        result.pop_back();
    }
    return result.empty() ? info->name : result;
}

//! Shrinks the font until the whole name fits above the grid, cutting it with "..." only
//! when even the smallest size is too wide. Sizes are even numbers so the font keeps few
//! glyph caches.
void GuiIconGrid::setTitleText(const std::string &text) {
    constexpr int32_t MAX_WIDTH = 1150;
    constexpr int32_t MAX_SIZE  = 40;
    constexpr int32_t MIN_SIZE  = 26;

    if (messageText == text) return;
    messageShown = !text.empty();
    messageText  = text;
    gameTitle.setMaxWidth(0, GuiText::DOTTED); // measure without clamping
    gameTitle.setFontSize(MAX_SIZE);
    gameTitle.setText(text.c_str());

    int32_t width = gameTitle.getTextWidth();
    if (width > MAX_WIDTH) {
        int32_t size = (MAX_SIZE * MAX_WIDTH / width) & ~1;
        size         = std::max(size, MIN_SIZE);
        gameTitle.setFontSize(size);
        while (size > MIN_SIZE && gameTitle.getTextWidth() > MAX_WIDTH) {
            size -= 2;
            gameTitle.setFontSize(size);
        }
    }
    gameTitle.setMaxWidth(MAX_WIDTH, GuiText::DOTTED);
}

bool GuiIconGrid::GameInfoContainer::refreshNames() {
    tags       = GamePicker::normalizeForSearch(SearchTags::forGame(*info));
    searchName = GamePicker::normalizeForSearch(info->name);
    auto key   = GamePicker::normalizeForSearch(displayName(info));
    if (key == sortName) {
        return false;
    }
    sortName = std::move(key);
    return true;
}

void GuiIconGrid::rebuildIndex() {
    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    std::vector<GamePicker::Index::Entry> entries;
    entries.reserve(gameInfoContainers.size());
    for (const auto &item : gameInfoContainers) {
        const auto id = item.first;
        //! Use the ID, since homebrew without a splash can report a system app type.
        entries.push_back({id, Folders::folderOf(id), isSystemTitleId(id), item.second->sortName});
    }
    library.rebuild(std::move(entries));
    indexDirty = false;
}

bool GuiIconGrid::rebuildLayout() {
    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    if (indexDirty) {
        rebuildIndex();
    }
    std::vector<uint64_t> result;
    if (isSearching()) {
        result            = GamePicker::rankedSearch(library, [this](uint64_t id) {
            auto it = gameInfoContainers.find(id);
            if (it == gameInfoContainers.end()) return GamePicker::Rank::None;
            auto &entry = *it->second;
            entry.rank  = entry.score(query);
            return entry.rank;
                   });
        const auto &prefs = QuickSettings::get();
        if (order == SearchUi::Order::Alphabetical) {
            std::stable_sort(result.begin(), result.end(), [this](uint64_t a, uint64_t b) {
                return gameInfoContainers.at(a)->sortName < gameInfoContainers.at(b)->sortName;
            });
        } else if (order == SearchUi::Order::Favorites)
            SearchUi::promote(result, prefs.favorites);
        else if (order == SearchUi::Order::Recent)
            SearchUi::promote(result, prefs.recent);
    } else {
        result = library.browse(currentFolder);
        GridOrder::apply(currentFolder, result);
    }
    if (inRows()) {
        rows.populate(result, previousPrefs, [this](uint64_t id) { return gameInfoContainers.count(id) != 0; });
    }
    matchesDirty = false;
    if (!layout.replace(std::move(result))) {
        return false;
    }
    displayOrderVersion++;
    bUpdatePositions = true;
    return true;
}

void GuiIconGrid::setResultOrder(SearchUi::Order value) {
    if (!isSearching() || order == value) return;
    order                   = value;
    searchFocus.followFirst = true;
    rebuildLayout();
    setSelectedGame(layout.choose(0));
    bUpdatePositions = true;
}

void GuiIconGrid::setFilter(const std::string &filter) {
    GamePicker::Query next(filter);
    // Even a case- or accent-only edit changes the user's visible spelling.
    filterLabel = next.text.empty() ? "" : SearchUi::label(filter);
    if (next.sameAs(query)) {
        return;
    }
    if (!isSearching()) {
        beforeSearch = selectedGame;
    }
    query = std::move(next);
    if (!isSearching()) order = SearchUi::Order::Best;
    searchFocus.followFirst = isSearching();
    rebuildLayout();
    bUpdatePositions = true;
    //! If the result lives outside the original folder (or no titles matched),
    //! return to the previous selection instead of jumping to the first page.
    setSelectedGame(isSearching() ? layout.choose(0) : layout.choose(selectedGame, beforeSearch));
}

void GuiIconGrid::jumpTo(uint64_t id) {
    if (layout.offset(id) < 0) return;
    setSelectedGame(id);
    currentLeftPosition = targetLeftPosition = -curPage * PAGE_STRIDE;
    bUpdatePositions                         = true;
}

void GuiIconGrid::setSelectedGame(uint64_t idx) {
    //! Only update the two affected icons, even with hundreds of games.
    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    auto previous = gameInfoContainers.find(selectedGame);
    if (previous != gameInfoContainers.end() && selectedGame != idx) {
        previous->second->image->setSelected(false);
    }
    selectedGame = idx;
    selectedSlot = layout.offset(idx);
    if (inRows()) {
        rows.focus(selectedSlot);
        bUpdatePositions = true;
    }
    setTitleText("");
    auto current = gameInfoContainers.find(idx);
    if (current != gameInfoContainers.end()) {
        current->second->image->setSelected(true);
        bubbleName = displayName(current->second->info);
    } else {
        bubbleName.clear();
    }
    int32_t page = selectedSlot >= 0 ? selectedSlot / GamePicker::PER_PAGE : 0;
    if (page != curPage) {
        curPage          = page;
        bUpdatePositions = true;
    }
}

uint64_t GuiIconGrid::getSelectedGame(void) {
    return selectedGame;
}

void GuiIconGrid::OnGameTitleListUpdated(GameList *gameList) {
    const auto titles = gameList->snapshot();
    bool firstList;
    {
        std::lock_guard<std::recursive_mutex> guard(containerMutex);
        firstList = gameInfoContainers.empty();
        std::set<uint64_t> present;
        for (auto *info : titles) {
            present.insert(info->titleId);
            if (gameInfoContainers.find(info->titleId) == gameInfoContainers.end()) {
                OnGameTitleAdded(info);
            }
        }

        for (auto it = gameInfoContainers.begin(); it != gameInfoContainers.end();) {
            if (Folders::isFolder(it->first) || present.count(it->first) != 0) {
                ++it;
                continue;
            }
            DEBUG_FUNCTION_LINE("Removing %016llX", it->first);
            remove(it->second->button);
            delete it->second;
            it = gameInfoContainers.erase(it);
        }
    }

    setupFolders();
    indexDirty = true;

    //! Only the initial list should open the last launched title's folder. A search
    //! may select a title in another folder while USB titles are still appearing.
    if (firstList && !isSearching() && !inRows()) {
        currentFolder = Folders::folderOf(selectedGame);
    }
    afterFolderChange(selectedGame);

    //! show the page of the selected title right away, without scrolling there
    targetLeftPosition  = -curPage * PAGE_STRIDE;
    currentLeftPosition = targetLeftPosition;
}

void GuiIconGrid::navigate(GamePicker::Move direction) {
    uint64_t next = 0;
    if (inRows()) {
        int slot = rows.move(selectedSlot, direction);
        if (slot >= 0 && (size_t) slot < layout.ids().size()) next = layout.ids()[slot];
    } else {
        next = layout.move(selectedGame, direction);
    }
    if (next == 0) {
        return;
    }
    int32_t pageBefore = curPage;
    setSelectedGame(next);
    gameSelectionChanged(this, selectedGame);
    Sounds::play(curPage != pageBefore ? Sounds::Id::Page : Sounds::Id::Select);
}

void GuiIconGrid::OnLeftArrowClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    navigate(GamePicker::Move::PreviousPage);
}

void GuiIconGrid::OnRightArrowClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    navigate(GamePicker::Move::NextPage);
}

void GuiIconGrid::OnLeftClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    navigate(GamePicker::Move::Left);
}

void GuiIconGrid::OnRightClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    navigate(GamePicker::Move::Right);
}

void GuiIconGrid::OnDownClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    navigate(GamePicker::Move::Down);
}

void GuiIconGrid::OnUpClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    navigate(GamePicker::Move::Up);
}

void GuiIconGrid::OnLaunchClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    //! do not auto launch when wiimote is pointing to screen and presses A
    if ((trigger == &buttonATrigger) && (controller->chan & (GuiTrigger::CHANNEL_2 | GuiTrigger::CHANNEL_3 | GuiTrigger::CHANNEL_4 | GuiTrigger::CHANNEL_5)) && controller->data.validPointer) {
        return;
    }
    activateSelection();
}

void GuiIconGrid::activateSelection() {
    uint64_t titleId = getSelectedGame();
    //! Ignore events from the previous page, folder or filter while the view changes.
    if (bUpdatePositions || currentLeftPosition != -curPage * PAGE_STRIDE || !layout.onPage(titleId, curPage)) {
        return;
    }
    if (Folders::isFolder(titleId)) {
        Sounds::play(Sounds::Id::Folder);
        openFolder(titleId);
        folderOpened(this, titleId);
        return;
    }
    {
        std::lock_guard<std::recursive_mutex> guard(containerMutex);
        auto it = gameInfoContainers.find(titleId);
        if (it == gameInfoContainers.end() || it->second->info == nullptr) {
            DEBUG_FUNCTION_LINE("Nothing selected (%016llX), ignoring launch", titleId);
            return;
        }
        DEBUG_FUNCTION_LINE("Tried to launch %s (%016llX)", it->second->info->name.c_str(), titleId);
    }
    gameLaunchClicked(this, titleId);
}

void GuiIconGrid::OnGameButtonClick(GuiButton *button, const GuiController *controller, GuiTrigger *trigger) {
    if (bUpdatePositions || currentLeftPosition != -curPage * PAGE_STRIDE) {
        return;
    }
    for (auto id : visibleTitles) {
        auto item = gameInfoContainers.find(id);
        if (item == gameInfoContainers.end() || item->second->button != button) {
            continue;
        }
        //! A peeking icon may select another page. Opening requires a settled
        //! page and a second click on the same selected icon.
        if (id == selectedGame) {
            OnLaunchClick(button, controller, trigger);
        } else if (layout.offset(id) >= 0) {
            setSelectedGame(id);
            gameSelectionChanged(this, selectedGame);
            Sounds::play(Sounds::Id::Select);
        }
        return;
    }
}

void GuiIconGrid::OnGameTitleAdded(gameInfo *info) {
    Folders::observeStorage(*info);
    DEBUG_FUNCTION_LINE_VERBOSE("Adding %016llX", info->titleId);
    GuiImageData *imageData = &noIcon;
    if (info->imageData != nullptr) {
        imageData = info->imageData;
    }
    GameIcon *image = new GameIcon(imageData);
    image->setSelected(info->titleId == selectedGame);

    GuiButton *button = new GuiButton(noIcon.getWidth(), noIcon.getHeight());
    button->setImage(image);
    button->setPosition(0, 0);
    button->setEffectGrow();
    button->setTrigger(&touchTrigger);
    button->setTrigger(&wpadTouchTrigger);
    button->clicked.connect(this, &GuiIconGrid::OnGameButtonClick);

    GameInfoContainer *container = new GameInfoContainer(button, image, info);
    container->refreshNames();
    setUpdateBadge(container, Updates::hasUpdate(info->titleId));
    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    gameInfoContainers[info->titleId] = container;
    indexDirty                        = true;
    bUpdatePositions                  = true;
}

void GuiIconGrid::setUpdateBadge(GameInfoContainer *container, bool show) {
    if (container == nullptr || container->button == nullptr || updateBadgeData == nullptr) {
        return;
    }
    if (show && container->badge == nullptr) {
        container->badge = new GuiImage(updateBadgeData);
        container->badge->setParent(this); // drawn in drawIconOverlays
    } else if (!show && container->badge != nullptr) {
        AsyncExecutor::pushForDelete(container->badge);
        container->badge = nullptr;
    }
}

void GuiIconGrid::OnGameTitleUpdated(gameInfo *info) {
    DEBUG_FUNCTION_LINE_VERBOSE("Updating infos of %016llX", info->titleId);
    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    auto it = gameInfoContainers.find(info->titleId);
    if (it == gameInfoContainers.end()) {
        return;
    }
    auto *container = it->second;
    container->updateImageData();
    if (container->refreshNames()) {
        indexDirty = true;
    } else if (isSearching() && container->rank != container->score(query)) {
        //! A late exact match can outrank a prefix without changing membership.
        matchesDirty = true;
    }
    if (info->titleId == selectedGame) {
        bubbleName = displayName(info);
    }
}

void GuiIconGrid::process() {
    const auto &prefs  = QuickSettings::get();
    const bool changed = prefs.layout != previousPrefs.layout ||
                         (prefs.layout == QuickSettings::Layout::Rows && (prefs.firstRow != previousPrefs.firstRow ||
                                                                          prefs.favorites != previousPrefs.favorites || prefs.recent != previousPrefs.recent || prefs.history != previousPrefs.history));
    if (isSearching() && ((order == SearchUi::Order::Favorites && prefs.favorites != previousPrefs.favorites) ||
                          (order == SearchUi::Order::Recent && prefs.recent != previousPrefs.recent))) {
        matchesDirty  = true;
        previousPrefs = prefs;
    }
    if (order == SearchUi::Order::Recent && !prefs.history) {
        order        = SearchUi::Order::Best;
        matchesDirty = true;
    }
    if (changed) {
        previousPrefs    = prefs;
        bUpdatePositions = true;
        ++displayOrderVersion;
        if (!inCovers()) dashboard.clearCovers();
    }
    if (indexDirty || matchesDirty || changed) {
        if (rebuildLayout() || changed) {
            uint64_t previous = selectedGame;
            setSelectedGame(searchFocus.select(layout, previous, Folders::folderOf(previous)));
            if (selectedGame != previous) {
                gameSelectionChanged(this, selectedGame);
            }
        }
    }

    //! ease out: fast at first, slowing down near the page
    if (currentLeftPosition != targetLeftPosition) {
        int32_t diff = targetLeftPosition - currentLeftPosition;
        int32_t step = std::max<int32_t>(8, std::abs(diff) / 5);
        if (std::abs(diff) <= step) {
            currentLeftPosition = targetLeftPosition;
        } else {
            currentLeftPosition += diff > 0 ? step : -step;
        }
        bUpdatePositions = true;
    }

    if (bUpdatePositions) {
        bUpdatePositions = false;
        updateButtonPositions();
    }

    //! fade the folder color in when a folder opens and out when it closes
    if (currentFolder != 0 && currentFolder != folderTintFor) {
        uint32_t rgb = Folders::folderColor(currentFolder);
        folderTint.setImageColor((GX2Color){(uint8_t) (rgb >> 16), (uint8_t) (rgb >> 8), (uint8_t) rgb, 255});
        folderTintFor = currentFolder;
    }
    float tintTarget = currentFolder != 0 ? (Theme::illustrated() ? 0.18f : 0.35f) : 0.0f;
    if (!QuickSettings::get().motion) folderTintAlpha = tintTarget;
    else if (folderTintAlpha < tintTarget) {
        folderTintAlpha = std::min(tintTarget, folderTintAlpha + 0.035f);
    } else if (folderTintAlpha > tintTarget) {
        folderTintAlpha = std::max(tintTarget, folderTintAlpha - 0.035f);
    }
    folderTint.setAlpha(folderTintAlpha);

    //! game update notice: badges when the result of the check changes, text for the selection
    uint32_t updates = Updates::generation();
    if (updates != updatesSeen) {
        updatesSeen = updates;
        std::lock_guard<std::recursive_mutex> guard(containerMutex);
        for (auto const &x : gameInfoContainers) {
            setUpdateBadge(x.second, Updates::hasUpdate(x.first));
        }
    }
    //! inside a folder or a search the bottom bar replaces the message line
    bool searching = isSearching();
    bool inFolder  = currentFolder != 0 || searching;
    if (inFolder != folderBarVisible || searching != searchBarShown) {
        applyFolderBar(currentFolder != 0, searching);
    }
    if (inFolder && !searching) {
        std::string label = Folders::folderName(currentFolder);
        if (selectedSlot >= 0) {
            label = std::to_string(selectedSlot + 1) + " / " + std::to_string(layout.ids().size()) + "   " + label;
        }
        std::string barText = messageShown ? messageText : label;
        if (barText != folderBarShown) {
            folderBarShown = barText;
            folderBarText.setText(barText.c_str());
        }
    }

    //! same spot as the messages, which win
    // Badges already reflect this generation. Avoid a second mutex lookup every frame.
    auto selected   = gameInfoContainers.find(selectedGame);
    bool showNotice = !messageShown && !inFolder && selected != gameInfoContainers.end() && selected->second->badge;
    if (showNotice != noticeShown) {
        noticeShown = showNotice;
        updateNotice.setText(showNotice ? "Update available" : "");
    }

    GuiFrame::process();
}

//! Search has a separate toolbar shared by both displays.
void GuiIconGrid::applyFolderBar(bool inFolder, bool searching) {
    bool bar         = inFolder || searching;
    bool wrench      = inFolder && !searching;
    folderBarVisible = bar;
    searchBarShown   = searching;
    for (GuiElement *e : std::initializer_list<GuiElement *>{folderBarImage, &folderBarText, folderBackButton}) {
        e->setVisible(wrench);
    }
    folderWrenchButton->setVisible(wrench);
    //! setState only adds state bits, enabling needs clearState. The back tab is only hidden,
    //! never disabled: the tap that closes the folder would stay pressed on a disabled button
    //! and the next tap on the tab would be ignored (OnBackClick does nothing on the main grid).
    if (wrench) {
        folderWrenchButton->clearState(GuiElement::STATE_DISABLED);
    } else {
        folderWrenchButton->setState(GuiElement::STATE_DISABLED);
    }
    folderBackButton->clearState(GuiElement::STATE_DISABLED);
    gameTitle.setVisible(!bar);
    folderBarShown.clear(); // set the text again for the new mode
}

void GuiIconGrid::setVisible(bool v) {
    GuiFrame::setVisible(v);
    if (!v) dashboard.clearCovers();
    if (v) {
        //! hide again what isn't on the current page / in the current folder
        applyFolderBar(currentFolder != 0, isSearching());
        updateButtonPositions();
    }
}

void GuiIconGrid::update(GuiController *c) {
    GuiFrame::update(c);
}

void GuiIconGrid::placeRows() {
    const auto &ids = layout.ids();
    for (int i = 0; i < Dashboard::ROWS; ++i) {
        const auto &row = rows[i];
        for (int slot = row.first(); slot < row.limit() && (size_t) slot < ids.size(); ++slot) {
            auto found = gameInfoContainers.find(ids[slot]);
            if (found == gameInfoContainers.end()) continue;
            auto *item = found->second;
            item->button->setPosition(Dashboard::X(slot - row.first()), Dashboard::Y(i));
            item->button->setVisible(true);
            item->image->setScale(0.78f);
            append(item->button);
            visibleTitles.push_back(ids[slot]);
        }
    }
}

void GuiIconGrid::updateButtonPositions() {
    std::lock_guard<std::recursive_mutex> containerLock(containerMutex);
    //! The arrows are only hidden on the first / last page, never disabled: a button that
    //! gets disabled while its trigger is held (L that just went to the first page) never
    //! sees the release, keeps the press and ignored L (or R, or a tap) afterwards.
    //! navigate() itself stops at the first and the last page.
    arrowRightButton.setVisible(false);
    arrowLeftButton.setVisible(false);


    //! Only the few pages in view have attached buttons. A folder may have been
    //! deleted since the previous frame, so resolve its ID before using a button.
    for (auto id : visibleTitles) {
        auto it = gameInfoContainers.find(id);
        if (it != gameInfoContainers.end()) {
            remove(it->second->button);
            it->second->image->setVisible(true);
            it->second->image->setScale(1.0f);
        }
    }
    visibleTitles.clear();

    for (auto const &x : emptyButtons) {
        remove(x);
    }

    //! always the same list the navigation uses: search results, folder content or the
    //! main grid (which hides what is inside folders)
    const auto &ids = layout.ids();

    const auto pages      = layout.pageCount();
    uint32_t emptyIconUse = 0;

    if (curPage < 0) {
        curPage = 0;
    }
    if ((uint32_t) curPage >= pages) {
        curPage = pages - 1;
    }

    targetLeftPosition = -curPage * PAGE_STRIDE;
    if (!QuickSettings::get().motion || inRows() || inCovers()) currentLeftPosition = targetLeftPosition;

    if (inRows()) {
        placeRows();
        arrowRightButton.setVisible(rows.move(selectedSlot, GamePicker::Move::NextPage) >= 0);
        arrowLeftButton.setVisible(rows.move(selectedSlot, GamePicker::Move::PreviousPage) >= 0);
        return;
    }

    if ((uint32_t) curPage < (pages - 1)) {
        arrowRightButton.setVisible(true);
        bringToFront(&arrowRightButton);
    }
    if (curPage > 0) {
        arrowLeftButton.setVisible(true);
        bringToFront(&arrowLeftButton);
    }

    constexpr int32_t PER_PAGE = MAX_COLS * MAX_ROWS;
    const float colStride      = noIcon.getWidth() * 1.5f;
    const float rowStride      = noIcon.getHeight() * 1.5f;
    //! a page is drawn when any of its tiles (half width ~93) reaches into the screen
    const float reach = getWidth() * 0.5f + (MAX_COLS * 0.5f - 0.5f) * colStride + 100.0f;

    //! empty slots mark free space on the main grid like in the Wii U Menu; in search
    //! results and folders they only bury the few real entries, leave the slot blank
    bool showEmptySlot = !inCovers() && !isSearching() && currentFolder == 0;

    for (uint32_t page = 0; page < pages; page++) {
        if (inCovers() && page != (uint32_t) curPage) continue;
        float pageX = currentLeftPosition + (float) page * PAGE_STRIDE;
        if (pageX < -reach || pageX > reach) {
            continue;
        }
        for (int32_t slot = 0; slot < PER_PAGE; slot++) {
            uint32_t i         = page * PER_PAGE + slot;
            int32_t col        = slot % MAX_COLS;
            int32_t row        = slot / MAX_COLS;
            GuiButton *element = nullptr;
            if (i < ids.size()) {
                auto it = gameInfoContainers.find(ids[i]);
                if (it != gameInfoContainers.end()) {
                    element = it->second->button;
                    if (inCovers() || isSearching()) it->second->image->setScale(0.86f);
                    visibleTitles.push_back(ids[i]);
                }
            }
            if (element == nullptr && showEmptySlot && emptyIconUse < emptyButtons.size()) {
                element = emptyButtons.at(emptyIconUse++);
            }
            if (element == nullptr) {
                continue;
            }
            float posX = pageX + (col - (MAX_COLS * 0.5f - 0.5f)) * colStride;
            float posY = -row * rowStride + (MAX_ROWS * 0.5f - 0.5f) * rowStride + 30.0f;
            if (isSearching()) posY = 164.0f - 170.0f * row;
            if (inCovers()) {
                posX = (col - 2) * 182.0f;
                posY = 164.0f - 170.0f * row;
            }
            element->setPosition(posX, posY);
            //! GuiFrame::setVisible(false) hid the icons that were on the grid back then; one
            //! that comes back (another page, a folder) has to be shown again
            element->setVisible(true);
            append(element);
        }
    }

    //! The arrows have to be drawn after the icons: they write depth for their whole
    //! (partly transparent) rectangle, so icons drawn later and scrolling under them were
    //! cut out, which showed up as a dark band behind the arrows while changing pages.
    if (arrowRightButton.isVisible()) {
        bringToFront(&arrowRightButton);
    }
    if (arrowLeftButton.isVisible()) {
        bringToFront(&arrowLeftButton);
    }
}

void GuiIconGrid::draw(CVideo *pVideo) {
    if (!isVisible()) {
        return; // the TV grid while the TV shows the game info
    }
    //! the BG needs to be rendered to stencil
    pVideo->setStencilRender(true);
    backgroundImage->draw(pVideo);
    if (!Theme::illustrated() && QuickSettings::get().motion) {
        particleBgImage.draw(pVideo);
    }
    //! drawn with the BG, where depth writes are off; with depth on this full screen
    //! quad would hide every icon behind it
    if (folderTintAlpha > 0.0f) {
        folderTint.draw(pVideo);
    }
    pVideo->setStencilRender(false);

    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    if (inRows()) {
        GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
        dashboard.drawRows(pVideo, rows, selectedSlot);
        GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
    }
    if (inCovers()) {
        dashboard.refreshCovers(catalog, layout.ids(), curPage);
        for (auto id : visibleTitles) {
            auto it = gameInfoContainers.find(id);
            if (it != gameInfoContainers.end()) it->second->image->setVisible(!dashboard.cover(id));
        }
    }
    GuiFrame::draw(pVideo);
    drawIconOverlays(pVideo);
    drawPageDots(pVideo);
    if (inRows() || inCovers() || isSearching()) dashboard.drawHeading(pVideo, bubbleName);
    else
        drawNameBubble(pVideo);
}

//! containerMutex is held
void GuiIconGrid::drawIconOverlays(CVideo *pVideo) {
    float reach = getWidth() * 0.5f + 100.0f;
    GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
    for (auto id : visibleTitles) {
        auto it = gameInfoContainers.find(id);
        if (it == gameInfoContainers.end()) {
            continue;
        }
        GameInfoContainer *container = it->second;
        float cx                     = container->button->getCenterX();
        float cy                     = container->button->getCenterY();
        if (cx < -reach || cx > reach) {
            continue;
        }
        if (inCovers()) {
            auto *poster = dashboard.cover(id);
            if (poster) dashboard.drawPoster(pVideo, poster, cx, cy, id == selectedGame);
        }
        auto label = folderLabels.find(id);
        if (label != folderLabels.end()) {
            label->second->setPosition(cx, cy);
            label->second->draw(pVideo);
        }
        if (container->badge != nullptr) {
            const float offset = inRows() || inCovers() ? 54.0f : 70.0f;
            container->badge->setPosition(cx + offset, cy + offset);
            container->badge->draw(pVideo);
        }
    }
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
}

//! page indicator at the top: one dot per page, the current one wider and cyan
void GuiIconGrid::drawPageDots(CVideo *pVideo) {
    const auto pageCount = layout.pageCount();
    if (pageCount <= 1) {
        return;
    }
    const PageDots dots(pageCount, getWidth());
    for (uint32_t i = 0; i < pageCount; i++) {
        GuiImage *dot = i == (uint32_t) curPage ? pageDotActive : pageDot;
        dot->setPosition(dots.x(i), PageDots::Y);
        dot->draw(pVideo);
    }
}

//! containerMutex is held
void GuiIconGrid::drawNameBubble(CVideo *pVideo) {
    if (selectedGame == 0 || bubbleName.empty()) {
        return;
    }
    auto it = gameInfoContainers.find(selectedGame);
    if (it == gameInfoContainers.end() || it->second->button == nullptr) {
        return;
    }
    GuiButton *button = it->second->button;
    if (std::find(visibleTitles.begin(), visibleTitles.end(), selectedGame) == visibleTitles.end()) {
        return; // not on the visible pages
    }
    float halfW = getWidth() * 0.5f;
    float cx    = button->getCenterX();
    float cy    = button->getCenterY();
    if (cx < -halfW || cx > halfW) {
        return; // scrolled out while changing pages
    }

    if (bubbleShownName != bubbleName) {
        bubbleShownName = bubbleName;
        bubbleText.setText(bubbleName.c_str());
    }

    //! layout units; the tile around a 128 icon is ~186 wide, the pointer tip touches it
    constexpr float BODY_H    = 64.0f;
    constexpr float RADIUS    = 32.0f;
    constexpr float PADDING   = 28.0f;
    constexpr float TIP_DIST  = 87.0f;
    constexpr float BODY_DIST = TIP_DIST + 49.0f;
    float textW               = std::min(bubbleText.getTextWidth(), 700);
    float bodyW               = std::max(textW + PADDING * 2.0f, 120.0f);
    bool below                = cy > 150.0f; // top row: no room above
    float bodyX               = std::max(-halfW + bodyW * 0.5f + 8.0f, std::min(halfW - bodyW * 0.5f - 8.0f, cx));
    float bodyY               = below ? cy - BODY_DIST : cy + BODY_DIST;
    float left                = bodyX - bodyW * 0.5f;
    float right               = bodyX + bodyW * 0.5f;

    bubbleLeft->setPosition(left + 10.0f, bodyY);
    bubbleRight->setPosition(right - 10.0f, bodyY);
    bubbleMid->setScaleX((bodyW - RADIUS * 2.0f + 2.0f) / bubbleMid->getWidth());
    bubbleMid->setPosition(bodyX, bodyY);
    float ptrX    = std::max(left + 40.0f, std::min(right - 40.0f, cx));
    GuiImage *ptr = below ? bubblePtrUp : bubblePtrDown;
    ptr->setPosition(ptrX, below ? bodyY + BODY_H * 0.5f + 7.0f : bodyY - BODY_H * 0.5f - 7.0f);
    bubbleText.setPosition(bodyX, bodyY);

    //! on top of the icons, which write depth
    GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
    bubbleLeft->draw(pVideo);
    bubbleMid->draw(pVideo);
    bubbleRight->draw(pVideo);
    ptr->draw(pVideo);
    bubbleText.draw(pVideo);
    GX2SetDepthOnlyControl(GX2_ENABLE, GX2_ENABLE, GX2_COMPARE_FUNC_LEQUAL);
}
