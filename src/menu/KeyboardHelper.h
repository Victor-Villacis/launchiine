#pragma once

#include "SearchInput.h"
#ifndef LAUNCHIINE_KEYBOARD_FIXTURE
#include <coreinit/filesystem.h>
#endif
#include <array>
#include <string>

class KeyboardHelper {
public:
    KeyboardHelper();

    ~KeyboardHelper();

    /**
     * Must be called once per frame while isReady(), also after the keyboard was closed so
     * its fade out animation can finish. Returns true once, in the frame the user pressed
     * OK or Cancel. Use wasConfirmed() to tell them apart.
     */
    bool checkResult();

    // Keep editing across HOME, but consume buffered input before accepting new presses.
    void resuming();

    // Abandon the previous user's input without sending a result or showing its fade-out.
    void dismiss();

    void drawTV();

    void drawDRC();

    //! maxTextLength: -1 for unlimited
    //! wpadChannel: 0-3 for the wireless controller that opened it, -1 for the GamePad
    bool openKeyboard(int32_t maxTextLength = -1, int32_t wpadChannel = -1, const std::string &initial = {});

    bool isReady() const {
        return keyboardCreated;
    }

    bool isOpen() const {
        return keyboardOpen;
    }

    bool wasConfirmed() const {
        return confirmed;
    }

    //! UTF-8
    std::string getResult();

private:
    void *workMemory      = nullptr;
    FSClient *fsClient    = nullptr;
    bool keyboardOpen     = false;
    bool keyboardCreated  = false;
    bool confirmed        = false;
    std::string resultStr = "";
    bool hidden           = false;

    struct Channel {
        bool waitForRelease = false;
        int extension       = -1;
        unsigned misses     = 0;

        void missing();
        bool accept(bool active, int type, bool draining);
    };

    unsigned drainFrames = 0;
    Channel gamePad{};
    std::array<Channel, 4> wireless{};
    SearchInput::Buffer initialText{};
};
