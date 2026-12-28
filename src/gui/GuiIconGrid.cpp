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
#include "gui/PlazaView.h"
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

    //! the arrow textures are 1.5x for 1080p
    arrowLeftImage.setScale(1.0f / 1.5f);
    arrowRightImage.setScale(1.0f / 1.5f);
    arrowLeftButton.setImage(&arrowLeftImage);
    arrowLeftButton.setEffectGrow();
    arrowLeftButton.setPosition(6, 0);
    arrowLeftButton.setAlignment(ALIGN_LEFT | ALIGN_MIDDLE);

    append(&arrowLeftButton);

    arrowRightButton.setImage(&arrowRightImage);
    arrowRightButton.setEffectGrow();
    arrowRightButton.setPosition(-6, 0);
    arrowRightButton.setAlignment(ALIGN_RIGHT | ALIGN_MIDDLE);
    append(&arrowRightButton);

    // The compact layout only has empty slots on its last page.
    for (int i = 0; i < GamePicker::PER_PAGE; i++) {
        GameIcon *image = new GameIcon(&emptyIcon);
        emptyIcons.push_back(image);
        GuiButton *button = new GuiButton(emptyIcon.getWidth(), emptyIcon.getHeight());
        button->setImage(image);
        button->setPosition(0, 0);
        //button->setEffectGrow();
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
    folderWrenchButton->setEffectGrow();
    append(folderWrenchButton);

    folderBackButton = new GuiButton(folderBackImage->getWidth() / 1.5f, folderBackImage->getHeight() / 1.5f);
    folderBackButton->setImage(folderBackImage);
    folderBackButton->setAlignment(ALIGN_LEFT | ALIGN_BOTTOM);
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

    for (size_t i = 0; i < attachedEmpty; ++i) remove(emptyButtons[i]);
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

    Resources::RemoveImageData(arrowLeftImageData);
    Resources::RemoveImageData(arrowRightImageData);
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

void GuiIconGrid::back() {
    if (isSearching()) {
        Sounds::play(Sounds::Id::Back);
        setFilter("");
        gameSelectionChanged(this, selectedGame);
    } else if (currentFolder) {
        Sounds::play(Sounds::Id::Back);
        openFolder(0);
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
        const auto score = [this](uint64_t id) {
            auto it = gameInfoContainers.find(id);
            if (it == gameInfoContainers.end()) return GamePicker::Rank::None;
            auto &entry = *it->second;
            entry.rank  = entry.score(query);
            return entry.rank;
        };
        result            = GamePicker::rankedSearch(library, score, order == SearchUi::Order::Alphabetical);
        const auto &prefs = QuickSettings::get();
        if (order == SearchUi::Order::Favorites)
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
    cancelPointer();
    viewport.layoutChanged();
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
    const int32_t slot = layout.offset(id);
    if (slot < 0) return;
    setSelectedGame(id, slot);
    viewport.select(curPage, false);
    bUpdatePositions = true;
}

void GuiIconGrid::setSelectedGame(uint64_t idx, int32_t slot) {
    cancelPointer();
    //! Only update the two affected icons, even with hundreds of games.
    std::lock_guard<std::recursive_mutex> guard(containerMutex);
    auto previous = gameInfoContainers.find(selectedGame);
    if (previous != gameInfoContainers.end() && selectedGame != idx) {
        previous->second->image->setSelected(false);
    }
    selectedGame = idx;
    selectedSlot = layout.offset(idx, slot);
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
    if (firstList && !isSearching() && !inRows() && gameList->getGameInfo(selectedGame)) {
        currentFolder = Folders::folderOf(selectedGame);
    }
    // Warm cached names may already be complete on the list event.
    // Follow a better late match only while the player has not navigated.
    afterFolderChange(isSearching() && searchFocus.followFirst ? 0 : selectedGame);

    //! show the page of the selected title right away, without scrolling there
    viewport.select(curPage, false);
}

void GuiIconGrid::navigate(GamePicker::Move direction) {
    const int32_t slot = inRows() ? rows.move(selectedSlot, direction) : layout.moveSlot(selectedSlot, direction);
    if (slot < 0 || (size_t) slot >= layout.ids().size() || !layout.ids()[slot]) return;
    int32_t pageBefore = curPage;
    setSelectedGame(layout.ids()[slot], slot);
    gameSelectionChanged(this, selectedGame);
    Sounds::play(curPage != pageBefore ? Sounds::Id::Page : Sounds::Id::Select);
}

void GuiIconGrid::activateSelection() {
    cancelPointer();
    uint64_t titleId = getSelectedGame();
    //! Ignore events from the previous page, folder or filter while the view changes.
    if (bUpdatePositions || !viewport.settled(curPage) || !layout.occupies(titleId, selectedSlot, curPage)) {
        return;
    }
    if (Folders::isFolder(titleId)) {
        Sounds::play(Sounds::Id::Folder);
        openFolder(titleId);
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

void GuiIconGrid::clickAt(const GuiController &controller) {
    if (bUpdatePositions || !viewport.settled(curPage)) {
        cancelPointer();
        return;
    }
    auto hit = [&](GuiButton &button) {
        return button.isVisible() && !button.isStateSet(STATE_DISABLED | STATE_DISABLE_INPUT, controller.chanIdx) &&
               button.isInside(controller.data.x, controller.data.y);
    };
    // The arrow overlays the peeking middle tile. One press goes only to
    // the topmost control, even when GuiFrame reorders children for drawing.
    const bool left = hit(arrowLeftButton);
    if (left || hit(arrowRightButton)) {
        cancelPointer();
        navigate(left ? GamePicker::Move::PreviousPage : GamePicker::Move::NextPage);
        return;
    }
    const bool goBack = hit(*folderBackButton);
    if (currentFolder && !isSearching() && (goBack || hit(*folderWrenchButton))) {
        cancelPointer();
        if (goBack) back();
        else
            folderMenuRequested(this, currentFolder);
        return;
    }
    for (auto id : visibleTitles) {
        auto item = gameInfoContainers.find(id);
        if (item == gameInfoContainers.end() || !hit(*item->second->button)) continue;
        const int32_t slot = layout.offset(id, id == selectedGame ? selectedSlot : -1);
        if (slot < 0) break;
        const bool selected = id == selectedGame && slot == selectedSlot;
        if (!selected) setSelectedGame(id, slot);
        const bool confirmed = !controller.chanIdx || pointer.confirm(controller.chanIdx, id, slot);
        if (selected && confirmed) {
            activateSelection();
        } else {
            gameSelectionChanged(this, selectedGame);
            Sounds::play(Sounds::Id::Select);
        }
        return;
    }
    cancelPointer();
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
    inputHandled       = false;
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
    if (viewport.advance()) bUpdatePositions = true;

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
    gameTitle.setVisible(!bar);
    folderBarShown.clear(); // set the text again for the new mode
}

void GuiIconGrid::setVisible(bool v) {
    cancelPointer();
    GuiFrame::setVisible(v);
    if (!v) dashboard.clearCovers();
    if (v) {
        //! hide again what isn't on the current page / in the current folder
        applyFolderBar(currentFolder != 0, isSearching());
        updateButtonPositions();
    }
}

void GuiIconGrid::update(GuiController *c) {
    if (!c || !isVisible() || isStateSet(STATE_DISABLED | STATE_HIDDEN | STATE_DISABLE_INPUT, c->chanIdx)) {
        cancelPointer();
        return;
    }
    // libgui handles hover. Dispatch each edge here instead of latching
    // GuiButtons across channels or losing releases when tiles detach.
    GuiFrame::update(c);
    const auto &pad     = c->data;
    const bool wireless = c->chanIdx != 0;
    if (wireless) pointer.observe(c->chanIdx, pad.validPointer && c->lastData.validPointer, pad.buttons_h & GuiTrigger::BUTTON_A);
    const auto down   = pad.buttons_d;
    using Pointer     = GamePicker::GridPointer;
    const auto target = Pointer::target(wireless, down == GuiTrigger::BUTTON_A, pad.touched && !c->lastData.touched, pad.validPointer, c->lastData.validPointer);
    if (inputHandled || (target == Pointer::Target::None && !down)) return;
    inputHandled = true;
    if (!wireless || target != Pointer::Target::Tile) cancelPointer();

    // Never move and launch the new, not-yet-rendered selection together.
    using GamePicker::Move;
    if (down & GuiTrigger::BUTTON_B) back();
    else if (down & GuiTrigger::BUTTON_Y) {
        if (selectedGame) folderMenuRequested(this, selectedGame);
    } else if (down & GuiTrigger::BUTTON_L)
        navigate(Move::PreviousPage);
    else if (down & GuiTrigger::BUTTON_R)
        navigate(Move::NextPage);
    else if (down & (GuiTrigger::BUTTON_LEFT | GuiTrigger::STICK_L_LEFT))
        navigate(Move::Left);
    else if (down & (GuiTrigger::BUTTON_RIGHT | GuiTrigger::STICK_L_RIGHT))
        navigate(Move::Right);
    else if (down & (GuiTrigger::BUTTON_UP | GuiTrigger::STICK_L_UP))
        navigate(Move::Up);
    else if (down & (GuiTrigger::BUTTON_DOWN | GuiTrigger::STICK_L_DOWN))
        navigate(Move::Down);
    else if (target == Pointer::Target::Tile)
        clickAt(*c);
    else if (target == Pointer::Target::Selection)
        activateSelection();
    else
        inputHandled = false;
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

    for (size_t i = 0; i < attachedEmpty; ++i) remove(emptyButtons[i]);
    attachedEmpty = 0;

    //! always the same list the navigation uses: search results, folder content or the
    //! main grid (which hides what is inside folders)
    const auto &ids = layout.ids();

    const auto pages = layout.pageCount();

    if (curPage < 0) {
        curPage = 0;
    }
    if ((uint32_t) curPage >= pages) {
        curPage = pages - 1;
    }

    viewport.select(curPage, QuickSettings::get().motion && !inRows() && !inCovers());

    if (inRows()) {
        placeRows();
        arrowRightButton.setVisible(rows.move(selectedSlot, GamePicker::Move::NextPage) >= 0);
        arrowLeftButton.setVisible(rows.move(selectedSlot, GamePicker::Move::PreviousPage) >= 0);
        return;
    }

    arrowRightButton.setVisible((uint32_t) curPage < pages - 1);
    arrowLeftButton.setVisible(curPage > 0);

    const bool compact       = inCovers() || isSearching();
    const bool showEmptySlot = !compact && currentFolder == 0;
    viewport.place(pages, getWidth(), inCovers(), isSearching(), [&](uint32_t i, int x, int y) {
        GuiButton *element = nullptr;
        if (i < ids.size()) {
            auto it = gameInfoContainers.find(ids[i]);
            if (it != gameInfoContainers.end()) {
                element = it->second->button;
                if (compact) it->second->image->setScale(0.86f);
                visibleTitles.push_back(ids[i]);
            }
        } else if (showEmptySlot && attachedEmpty < emptyButtons.size()) {
            element = emptyButtons[attachedEmpty++];
        }
        if (!element) return;
        element->setPosition(x, y);
        element->setVisible(true);
        append(element);
    });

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
    if (plaza && plaza->behindGrid()) {
        plaza->drawBackground(pVideo);
    } else if (!Theme::illustrated() && QuickSettings::get().motion) {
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
