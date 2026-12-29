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
#ifndef _APPLICATION_H
#define _APPLICATION_H

#include "gui/InputFrame.h"
#include "menu/MainWindow.h"
#include <gui/video/CVideo.h>

// forward declaration
class FreeTypeGX;
class GuiSound;

class Application {
public:
    Application();
    ~Application();
    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;
    int exec();

private:
    void loadMusic();
    void startMenuAudio();
    Accounts::Identity startupUser;
    bool audioPending = false;
    bool procUI(int64_t &acquiredAt);
    void executeThread();
    int64_t startedAt    = 0;
    bool exitApplication = false;
    GuiSound *bgMusic;
    CVideo *video;
    MainWindow *mainWindow;
    FreeTypeGX *fontSystem;
    uint8_t *customFont = nullptr;
    GuiController *controller[InputFrame::CHANNELS]{};
    InputFrame inputs;
    void readControllers();
    void resetControllers();
};

#endif //_APPLICATION_H
