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

#include "gui/Gui.h"
#include "resources/Resources.h"

// Button-only shortcuts shared by both screens. Screen swap is handled by X in MainWindow.
class MainDrcButtonsFrame : public GuiFrame, public sigslot::has_slots<> {
public:
    MainDrcButtonsFrame(int32_t w, int32_t h)
        : GuiFrame(w, h), buttonClickSound(Resources::GetSound("settings_click_2.mp3")),
          settingsButton(w, h), gameListFilterButton(w, h) {
        settingsButton.setClickable(true);
        settingsButton.setTrigger(&settingsTrigger);
        settingsButton.setSoundClick(buttonClickSound);
        settingsButton.clicked.connect(this, &MainDrcButtonsFrame::OnSettingsButtonClick);
        append(&settingsButton);
        gameListFilterButton.setClickable(true);
        gameListFilterButton.setSoundClick(buttonClickSound);
        gameListFilterButton.setTrigger(&plusTrigger);
        gameListFilterButton.clicked.connect(this, &MainDrcButtonsFrame::OnGameListFilterButtonClicked);
        append(&gameListFilterButton);
    }

    ~MainDrcButtonsFrame() override {
        Resources::RemoveSound(buttonClickSound);
    }

    sigslot::signal1<GuiElement *> settingsButtonClicked;
    sigslot::signal1<GuiElement *> gameListFilterClicked;

private:
    void OnSettingsButtonClick(GuiButton *, const GuiController *, GuiTrigger *) {
        settingsButtonClicked(this);
    }

    void OnGameListFilterButtonClicked(GuiButton *, const GuiController *, GuiTrigger *) {
        gameListFilterClicked(this);
    }

    GuiSound *buttonClickSound;
    GuiButton settingsButton, gameListFilterButton;
    GuiTrigger settingsTrigger{GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_ZL, true};
    GuiTrigger plusTrigger{GuiTrigger::CHANNEL_ALL, GuiTrigger::BUTTON_PLUS, true};
};
