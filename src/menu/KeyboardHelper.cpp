#include "KeyboardHelper.h"
#ifndef LAUNCHIINE_KEYBOARD_FIXTURE
#include "utils/logger.h"
#include <coreinit/memdefaultheap.h>
#include <nn/swkbd.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>
#endif
#include "gui/ControllerFamily.h"
#include <cstring>

KeyboardHelper::KeyboardHelper() {
    fsClient = (FSClient *) MEMAllocFromDefaultHeap(sizeof(FSClient));
    if (fsClient == nullptr) {
        DEBUG_FUNCTION_LINE("Failed to allocate FSClient");
        return;
    }
    if (FSAddClient(fsClient, FS_ERROR_FLAG_ALL) != FS_STATUS_OK) {
        DEBUG_FUNCTION_LINE("Failed to register keyboard FSClient");
        MEMFreeToDefaultHeap(fsClient);
        fsClient = nullptr;
        return;
    }

    uint32_t workMemorySize = nn::swkbd::GetWorkMemorySize(0);
    workMemory              = MEMAllocFromDefaultHeap(workMemorySize);
    if (workMemory == nullptr) {
        DEBUG_FUNCTION_LINE("Failed to allocate swkbd work memory");
        FSDelClient(fsClient, FS_ERROR_FLAG_ALL);
        MEMFreeToDefaultHeap(fsClient);
        fsClient = nullptr;
        return;
    }
    memset(workMemory, 0, workMemorySize);

    nn::swkbd::CreateArg createArg;
    createArg.regionType = nn::swkbd::RegionType::Europe;
    createArg.workMemory = workMemory;
    createArg.fsClient   = fsClient;
    DEBUG_FUNCTION_LINE("Calling create");
    if (!nn::swkbd::Create(createArg)) {
        DEBUG_FUNCTION_LINE("Failed to create keyboard");
        MEMFreeToDefaultHeap(workMemory);
        workMemory = nullptr;
        FSDelClient(fsClient, FS_ERROR_FLAG_ALL);
        MEMFreeToDefaultHeap(fsClient);
        fsClient = nullptr;
        return;
    }

    keyboardCreated = true;
}

KeyboardHelper::~KeyboardHelper() {
    if (keyboardCreated) {
        nn::swkbd::Destroy();
        MEMFreeToDefaultHeap(this->workMemory);
        this->workMemory = nullptr;

        FSDelClient(fsClient, FS_ERROR_FLAG_ALL);
        MEMFreeToDefaultHeap(this->fsClient);
        this->fsClient  = nullptr;
        keyboardCreated = false;
    }
}

bool KeyboardHelper::openKeyboard(int32_t maxTextLength, int32_t wpadChannel, const std::string &initial) {
    if (!keyboardCreated || keyboardOpen) {
        return false;
    }
    confirmed = false;
    resultStr.clear();
    nn::swkbd::AppearArg appearArg;
    appearArg.keyboardArg.configArg.languageType = nn::swkbd::LanguageType::English;
    //! controller type (0x04): Wii Remote / Pro Controller 0-3, or 4 for the GamePad
    appearArg.keyboardArg.configArg.unk_0x04 = (wpadChannel >= 0 && wpadChannel <= 3) ? (uint32_t) wpadChannel : 4;
    DEBUG_FUNCTION_LINE("Keyboard for %s", wpadChannel >= 0 ? "a wireless controller" : "the GamePad");
    appearArg.inputFormArg.maxTextLength = maxTextLength;
    if (!nn::swkbd::AppearInputForm(appearArg)) {
        DEBUG_FUNCTION_LINE("nn::swkbd::AppearInputForm failed");
        return false;
    }
    const auto length = SearchInput::prefill(initialText, initial, maxTextLength);
    if (length) {
        nn::swkbd::SetInputFormString(initialText.data());
        nn::swkbd::SetCursorPos(static_cast<int>(length));
    }
    hidden       = false;
    gamePad      = {};
    wireless     = {};
    keyboardOpen = true;
    // A delayed form may open just after HOME. Drain buffered input and
    // require each controller to report neutral before it can edit.
    resuming();
    return true;
}

std::string KeyboardHelper::getResult() {
    return resultStr;
}

void KeyboardHelper::resuming() {
    if (!keyboardOpen) return;
    drainFrames            = 3;
    gamePad.waitForRelease = true;
    for (auto &channel : wireless) channel.waitForRelease = true;
}

void KeyboardHelper::dismiss() {
    if (keyboardOpen) nn::swkbd::DisappearInputForm();
    keyboardOpen = confirmed = false;
    hidden                   = true;
    resultStr.clear();
    initialText.fill(0);
}

void KeyboardHelper::Channel::missing() {
    // Occasional gaps are normal. A longer gap requires a new baseline.
    if (misses < 3 && ++misses == 3) waitForRelease = true;
}

bool KeyboardHelper::Channel::accept(bool active, int type, bool draining) {
    misses = 0;
    if (extension != -1 && extension != type) waitForRelease = true;
    extension = type;
    if (draining || waitForRelease) {
        waitForRelease = active;
        return false;
    }
    return true;
}

namespace {
    template<class Pad>
    uint32_t buttons(const Pad &pad) {
        return pad.hold | pad.trigger | pad.release;
    }

} // namespace

bool KeyboardHelper::checkResult() {
    if (!keyboardCreated) return false;

    // Closed forms need Calc for fade-out. Never steal those samples from the menu.
    VPADStatus vpadStatus{};
    nn::swkbd::ControllerInfo controllerInfo{};
    controllerInfo.vpad = &vpadStatus;
    bool systemInput = false, wirelessCancel = false;
    if (keyboardOpen) {
        VPADReadError error = VPAD_READ_NO_SAMPLES;
        if (VPADRead(VPAD_CHAN_0, &vpadStatus, 1, &error) <= 0 || error != VPAD_READ_SUCCESS) {
            if (error == VPAD_READ_INVALID_CONTROLLER) gamePad.waitForRelease = true;
            gamePad.missing();
            vpadStatus = {};
        } else {
            const auto keys = buttons(vpadStatus);
            systemInput     = keys & (VPAD_BUTTON_HOME | VPAD_BUTTON_SYNC);
            if (gamePad.accept(keys || vpadStatus.tpNormal.touched, 0, drainFrames != 0)) {
                VPADGetTPCalibratedPoint(VPAD_CHAN_0, &vpadStatus.tpNormal, &vpadStatus.tpNormal);
            } else {
                vpadStatus = {};
            }
        }
    }

    static KPADStatus kpadStatus[4];
    for (int32_t i = 0; i < 4; ++i) {
        controllerInfo.kpad[i] = nullptr;
        if (!keyboardOpen) continue;
        auto &channel = wireless[i];
        WPADExtensionType type;
        if (WPADProbe((WPADChan) i, &type) != 0) {
            channel.waitForRelease = true;
            continue;
        }
        auto &k = kpadStatus[i];
        if (KPADRead((WPADChan) i, &k, 1) <= 0) {
            channel.missing();
            continue;
        }
        const int device = ControllerFamily::of(type);
        if (k.error != 0 || device < 0 || device != ControllerFamily::of(k.extensionType)) {
            channel.waitForRelease = true;
            continue;
        }
        bool active, cancel;
        if (device == WPAD_EXT_PRO_CONTROLLER) {
            active = buttons(k.pro);
            systemInput |= (buttons(k.pro) & WPAD_PRO_BUTTON_HOME) != 0;
            cancel = k.pro.trigger & WPAD_PRO_BUTTON_B;
        } else {
            active = buttons(k);
            systemInput |= (buttons(k) & WPAD_BUTTON_HOME) != 0;
            if (device == WPAD_EXT_CLASSIC) {
                active |= buttons(k.classic) != 0;
                systemInput |= (buttons(k.classic) & WPAD_CLASSIC_BUTTON_HOME) != 0;
                cancel = k.classic.trigger & WPAD_CLASSIC_BUTTON_B;
            } else {
                cancel = k.trigger & WPAD_BUTTON_B;
            }
        }
        if (channel.accept(active, k.extensionType, drainFrames != 0)) {
            controllerInfo.kpad[i] = &k;
            wirelessCancel |= cancel;
        }
    }
    // HOME/SYNC on the last channel wins over a simultaneous OK/B elsewhere.
    if (systemInput) {
        resuming();
        vpadStatus = {};
        for (auto &status : controllerInfo.kpad) status = nullptr;
    }
    nn::swkbd::Calc(controllerInfo);

    if (nn::swkbd::IsNeedCalcSubThreadFont()) {
        nn::swkbd::CalcSubThreadFont();
    }

    if (nn::swkbd::IsNeedCalcSubThreadPredict()) {
        nn::swkbd::CalcSubThreadPredict();
    }

    if (!keyboardOpen) {
        return false;
    }

    const bool ok     = nn::swkbd::IsDecideOkButton(nullptr);
    const bool cancel = nn::swkbd::IsDecideCancelButton(nullptr) || wirelessCancel;
    if (drainFrames) {
        --drainFrames;
        return false;
    }
    if (!ok && !cancel) {
        return false;
    }

    confirmed = ok && !cancel;
    if (confirmed) {
        resultStr = SearchInput::utf16ToUtf8(nn::swkbd::GetInputFormString(), SearchInput::MAX_UNITS);
    }
    keyboardOpen = false;
    nn::swkbd::DisappearInputForm();
    return true;
}

void KeyboardHelper::drawDRC() {
    if (!hidden) nn::swkbd::DrawDRC();
}

void KeyboardHelper::drawTV() {
    if (!hidden) nn::swkbd::DrawTV();
}
