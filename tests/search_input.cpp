#include "menu/SearchInput.h"
#include "menu/PathLines.h"
#include <cassert>
#include <iostream>
#include <cstdlib>
#include <utility>

// Drive KeyboardHelper itself. Failures intentionally leave nonzero data in the output
// buffers so the fixture will expose a skipped sample-count/error check.
#define DEBUG_FUNCTION_LINE(...) ((void) 0)
struct FSClient {};
enum { FS_ERROR_FLAG_ALL, FS_STATUS_OK = 0 };
static bool fsFailure;
static int registeredClients;
static int FSAddClient(FSClient *, int) {
    if (fsFailure) return -1;
    ++registeredClients;
    return FS_STATUS_OK;
}
static void FSDelClient(FSClient *, int) { assert(--registeredClients == 0); }
static void *MEMAllocFromDefaultHeap(size_t n) { return std::malloc(n); }
static void MEMFreeToDefaultHeap(void *p) { std::free(p); }

using WPADChan = int;
using WPADExtensionType = int;
using VPADReadError = int;
enum {
    VPAD_CHAN_0 = 0, VPAD_READ_SUCCESS = 0, VPAD_READ_NO_SAMPLES = -1, VPAD_READ_INVALID_CONTROLLER = -2,
    VPAD_BUTTON_HOME = 2, VPAD_BUTTON_SYNC = 1, WPAD_EXT_CORE = 0, WPAD_EXT_NUNCHUK = 1, WPAD_EXT_CLASSIC = 2,
    WPAD_EXT_MPLUS = 5, WPAD_EXT_MPLUS_NUNCHUK = 6, WPAD_EXT_MPLUS_CLASSIC = 7, WPAD_EXT_PRO_CONTROLLER = 31,
    WPAD_BUTTON_HOME = 1, WPAD_BUTTON_B = 2, WPAD_PRO_BUTTON_HOME = 4, WPAD_PRO_BUTTON_B = 8,
    WPAD_CLASSIC_BUTTON_HOME = 16, WPAD_CLASSIC_BUTTON_B = 32
};
struct Buttons { uint32_t hold{}, trigger{}, release{}; };
struct Touch { bool touched{}; };
struct VPADStatus : Buttons { Touch tpNormal; };
struct KPADStatus : Buttons {
    int error{}, extensionType{};
    Buttons pro, classic;
};
static VPADStatus gamepad;
static KPADStatus pads[4];
static int probes[] = {WPAD_EXT_CORE, -1, -1, -1};
static int vpadCount = 1, vpadError, kpadCount = 1, polls;
static int VPADRead(int, VPADStatus *out, int, int *err) {
    ++polls;
    *out = gamepad;
    *err = vpadError;
    return vpadCount;
}
static void VPADGetTPCalibratedPoint(int, Touch *, Touch *) {}
static int WPADProbe(int channel, int *type) {
    ++polls;
    *type = probes[channel];
    return *type < 0 ? -1 : 0;
}
static int KPADRead(int channel, KPADStatus *out, int) {
    *out = pads[channel];
    return kpadCount;
}

namespace nn::swkbd {
    enum class RegionType { Europe };
    enum class LanguageType { English };
    struct CreateArg { RegionType regionType; void *workMemory; FSClient *fsClient; };
    struct AppearArg {
        struct { struct { LanguageType languageType; uint32_t unk_0x04; } configArg; } keyboardArg;
        struct { int maxTextLength; } inputFormArg;
    };
    struct ControllerInfo { VPADStatus *vpad; KPADStatus *kpad[4]; };
    static bool ok, cancel, forwardedTouch, forwardedRemote;
    static int hiddenForms, draws, calculations;
    static std::u16string text;
    static uint32_t GetWorkMemorySize(int) { return 16; }
    static bool Create(const CreateArg &) { return true; }
    static void Destroy() {}
    static bool AppearInputForm(const AppearArg &) {
        ok = cancel = false;
        text.clear();
        return true;
    }
    static void DisappearInputForm() { ++hiddenForms; }
    static void SetInputFormString(const char16_t *s) { text = s; }
    static const char16_t *GetInputFormString() { return text.c_str(); }
    static void SetCursorPos(int pos) { assert(pos == int(text.size())); }
    static void Calc(const ControllerInfo &input) {
        ++calculations;
        forwardedTouch = input.vpad && input.vpad->tpNormal.touched;
        forwardedRemote = input.kpad[0] != nullptr;
    }
    static bool IsDecideOkButton(bool *) { return std::exchange(ok, false); }
    static bool IsDecideCancelButton(bool *) { return std::exchange(cancel, false); }
    static bool IsNeedCalcSubThreadFont() { return false; }
    static bool IsNeedCalcSubThreadPredict() { return false; }
    static void CalcSubThreadFont() {}
    static void CalcSubThreadPredict() {}
    static void DrawTV() { ++draws; }
    static void DrawDRC() { ++draws; }
}

#define LAUNCHIINE_KEYBOARD_FIXTURE
#include "menu/KeyboardHelper.cpp"
#undef LAUNCHIINE_KEYBOARD_FIXTURE

static void exerciseKeyboard() {
    using namespace nn::swkbd;
    fsFailure = true;
    {
        KeyboardHelper unavailable;
        assert(!unavailable.isReady() && !unavailable.openKeyboard() && !unavailable.checkResult());
    }
    fsFailure = false;
    KeyboardHelper keyboard;
    const auto drainOpening = [&] {
        for (int i = 0; i < 3; ++i) {
            assert(!keyboard.checkResult() && !forwardedTouch && !forwardedRemote);
        }
    };

    // HOME may return before a delayed edit has opened its form. An old
    // touch and B (including its release report) must stay out of swkbd.
    keyboard.resuming();
    assert(keyboard.isReady() && keyboard.openKeyboard(64, -1, u8"東京🎮"));
    gamepad.tpNormal.touched = true;
    pads[0].hold = pads[0].trigger = WPAD_BUTTON_B;
    ok = true;
    drainOpening();
    pads[0].trigger = 0;
    assert(!keyboard.checkResult() && !forwardedTouch && !forwardedRemote);
    pads[0].hold = 0;
    pads[0].release = WPAD_BUTTON_B;
    assert(!keyboard.checkResult() && !forwardedTouch && !forwardedRemote);
    pads[0] = {};
    gamepad = {};
    assert(!keyboard.checkResult() && !forwardedRemote);
    gamepad.tpNormal.touched = true;
    assert(!keyboard.checkResult() && forwardedTouch && forwardedRemote);
    gamepad = {};
    ok = true;
    assert(keyboard.checkResult() && keyboard.wasConfirmed() && keyboard.getResult() == u8"東京🎮");
    const int before = polls, previousCalculations = calculations;
    assert(!keyboard.checkResult() && polls == before && calculations == previousCalculations + 1);
    keyboard.drawTV();
    keyboard.drawDRC();
    assert(draws == 2);

    // A remote cancellation must also veto a simultaneous GamePad OK.
    assert(keyboard.openKeyboard());
    drainOpening();
    ok = true;
    pads[0].trigger = WPAD_BUTTON_B;
    assert(keyboard.checkResult() && !keyboard.wasConfirmed());
    pads[0] = {};

    // A stale HOME-era OK, held touch and held B never leave the editor.
    assert(keyboard.openKeyboard());
    drainOpening();
    keyboard.resuming();
    gamepad.tpNormal.touched = true;
    pads[0].trigger = WPAD_BUTTON_B;
    ok = cancel = true;
    for (int i = 0; i < 6; ++i) {
        assert(!keyboard.checkResult() && !forwardedTouch && !forwardedRemote);
    }
    pads[0] = {};
    assert(!keyboard.checkResult());
    pads[0].trigger = WPAD_BUTTON_B;
    assert(keyboard.checkResult() && !keyboard.wasConfirmed() && !forwardedTouch);

    assert(keyboard.openKeyboard());
    pads[0] = {};
    gamepad = {};
    drainOpening();
    gamepad.tpNormal.touched = true;
    vpadCount = 0;
    assert(!keyboard.checkResult() && !forwardedTouch);
    vpadCount = 1;
    vpadError = VPAD_READ_INVALID_CONTROLLER;
    assert(!keyboard.checkResult() && !forwardedTouch);
    vpadError = VPAD_READ_SUCCESS;
    assert(!keyboard.checkResult() && !forwardedTouch);
    gamepad = {};
    assert(!keyboard.checkResult());
    gamepad.tpNormal.touched = true;
    assert(!keyboard.checkResult() && forwardedTouch);

    // A late-channel HOME overrides an earlier cancel trigger and a pending OK.
    probes[3] = pads[3].extensionType = WPAD_EXT_PRO_CONTROLLER;
    pads[3].pro.hold = WPAD_PRO_BUTTON_HOME;
    pads[0].trigger = WPAD_BUTTON_B;
    ok = true;
    assert(!keyboard.checkResult() && !forwardedTouch && !forwardedRemote);
    pads[3].pro = {};
    gamepad = {};
    pads[0] = {};
    for (int i = 0; i < 4; ++i) assert(!keyboard.checkResult());
    gamepad.release = VPAD_BUTTON_SYNC;
    cancel = true;
    assert(!keyboard.checkResult() && !forwardedRemote);
    gamepad = {};
    for (int i = 0; i < 4; ++i) assert(!keyboard.checkResult());

    // Stale KPAD reports and an in-flight extension swap cannot synthesize B.
    pads[0].trigger = WPAD_BUTTON_B;
    pads[0].error = -1;
    assert(!keyboard.checkResult() && !forwardedRemote);
    pads[0].error = 0;
    assert(!keyboard.checkResult() && !forwardedRemote);
    pads[0] = {};
    assert(!keyboard.checkResult());
    pads[0].trigger = WPAD_BUTTON_B;
    probes[0] = WPAD_EXT_CLASSIC;
    assert(!keyboard.checkResult() && !forwardedRemote);
    pads[0].extensionType = WPAD_EXT_MPLUS_CLASSIC;
    pads[0].classic.trigger = WPAD_CLASSIC_BUTTON_B;
    assert(!keyboard.checkResult() && !forwardedRemote);
    pads[0].trigger = pads[0].classic.trigger = 0;
    assert(!keyboard.checkResult());
    pads[0].classic.trigger = WPAD_CLASSIC_BUTTON_B;
    assert(keyboard.checkResult() && !keyboard.wasConfirmed());

    // Unplugging, rejoining or missing several samples requires a neutral report.
    assert(keyboard.openKeyboard());
    pads[0].classic.trigger = 0;
    drainOpening();
    probes[0] = -1;
    assert(!keyboard.checkResult());
    probes[0] = WPAD_EXT_CLASSIC;
    pads[0].classic.trigger = WPAD_CLASSIC_BUTTON_B;
    assert(!keyboard.checkResult() && !forwardedRemote);
    pads[0].classic.trigger = 0;
    assert(!keyboard.checkResult());
    kpadCount = 0;
    for (int i = 0; i < 3; ++i) assert(!keyboard.checkResult() && !forwardedRemote);
    kpadCount = 1;
    pads[3].pro.trigger = WPAD_PRO_BUTTON_B;
    assert(!keyboard.checkResult());
    pads[3].pro.trigger = 0;
    assert(!keyboard.checkResult());
    pads[3].pro.trigger = WPAD_PRO_BUTTON_B;
    assert(keyboard.checkResult() && !keyboard.wasConfirmed());
    pads[3].pro.trigger = 0;

    // A user change must not submit a result, leak a fading form or steal menu input.
    assert(keyboard.openKeyboard(32, 0, "private text"));
    const int forms = hiddenForms, frames = draws, reads = polls;
    ok = true;
    keyboard.resuming();
    keyboard.dismiss();
    keyboard.dismiss();
    keyboard.drawTV();
    keyboard.drawDRC();
    assert(!keyboard.checkResult() && !keyboard.isOpen() && !keyboard.wasConfirmed() && keyboard.getResult().empty());
    assert(hiddenForms == forms + 1 && frames == draws && reads == polls);
    assert(keyboard.openKeyboard(32, 0, "new"));
    drainOpening();
    keyboard.drawTV();
    assert(draws == frames + 1);
    ok = true;
    assert(keyboard.checkResult() && keyboard.wasConfirmed() && keyboard.getResult() == "new");
}

int main() {
    exerciseKeyboard();
    assert(registeredClients == 0);
    std::cout << "PASS keyboard opening, HOME, hotplug, stale reports, user changes and result delivery\n";
    using namespace SearchInput;
    assert(PathLines::split("").empty());
    for (int n = 0; n < 90; ++n) {
        std::string path = "sd:/install/" + std::string(n, 'W') + u8"東京🎮 [0005000012345678]";
        auto lines = PathLines::split(path);
        std::string result;
        for (const auto &line : lines) {
            result += line;
            std::string_view part(line);
            int count = 0;
            while (!part.empty()) {
                assert(nextCodePoint(part) != 0xfffd);
                ++count;
            }
            assert(count && count <= 22);
        }
        assert(path == result);
    }
    Buffer buffer{};
    auto check = [&](std::string_view value, int32_t limit, std::u16string_view expected) {
        buffer.fill(0xFFFF);
        const auto n = prefill(buffer, value, limit);
        assert(n == expected.size() && buffer[n] == 0);
        assert(std::u16string_view(buffer.data(), n) == expected);
    };
    check("", -1, u"");
    check("abc", 0, u"");
    check("@snes world", 5, u"@snes");
    check(std::string_view("a\0b", 3), -1, u"a");
    check(u8"Pokémon 東京 🎮", -1, u"Pokémon 東京 🎮");
    assert(utf16ToUtf8(buffer.data(), MAX_UNITS) == u8"Pokémon 東京 🎮");
    check(u8"A🎮B", 2, u"A");
    check(u8"A🎮B", 3, u"A🎮");
    check(std::string(255, 'a') + u8"🎮", -1, std::u16string(255, u'a'));
    check(std::string(257, 'a'), 1000, std::u16string(256, u'a'));
    check("\xE0\x80\x80!", -1, u"\uFFFD!");
    check("\xED\xA0\x80", -1, u"\uFFFD");
    check("\xF4\x90\x80\x80", -1, u"\uFFFD");
    check("\xF0\x9F", -1, u"\uFFFD");
    check("\xF0\x9F!ok", -1, u"\uFFFD!ok");
    assert(utf16ToUtf8(u"🎮", 1) == u8"\uFFFD");
    assert(utf16ToUtf8(nullptr, MAX_UNITS).empty());
    std::cout << "PASS keyboard prefill, Unicode round trips, truncated pairs and malformed input\n";
}
