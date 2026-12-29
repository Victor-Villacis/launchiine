// Exercise the actual controller adapter with synthetic WPAD and Bloopair responses.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <limits>

using IOSHandle = int;
using IOSOpenMode = int;
using WPADChan = int;
using WPADExtensionType = int;
using VPADChan = int;
using VPADReadError = int;
struct VPADStatus { uint8_t battery; };
struct IOSVec { void *vaddr; uint32_t len; void *paddr; };
enum { VPAD_CHAN_0 = 0, VPAD_READ_INVALID_CONTROLLER = -2, WPAD_EXT_CORE = 0, WPAD_EXT_MPLUS = 5, WPAD_EXT_CLASSIC = 2, WPAD_EXT_MPLUS_CLASSIC = 7,
       WPAD_EXT_NUNCHUK = 1, WPAD_EXT_MPLUS_NUNCHUK = 6, WPAD_EXT_PRO_CONTROLLER = 31 };

static unsigned opens, closes, probes, reads, wpadProbes;
static int expectedChannel;
static int version = 0x010100, info = 6, mappingCount = 10, model = 0x10, level = 5;
static int IOS_Open(const char *name, int mode) {
    assert(!std::strcmp(name, "/dev/usb/btrm") && mode == 0);
    if (version == -1) return -1;
    ++opens;
    return 77;
}
static void IOS_Close(int fd) { assert(fd == 77); ++closes; }
static int IOS_Ioctlv(int fd, int command, int inputs, int outputs, IOSVec *vecs) {
    assert(fd == 77 && command == 0 && inputs == 1 && outputs == 1);
    assert(vecs[0].len == 4104 && vecs[1].len == 4108);
    for (int i = 0; i < 2; ++i) assert(reinterpret_cast<uintptr_t>(vecs[i].vaddr) % 128 == 0);
    auto request = static_cast<uint8_t *>(vecs[0].vaddr);
    auto response = static_cast<uint8_t *>(vecs[1].vaddr);
    assert(request[4096] == 16);
    if (!request[4097]) return version;
    assert(request[0] == 9 && !request[1]);
    if (request[4097] == 4) {
        response[0] = model;
        return info;
    }
    assert(request[4097] == 10);
    // A/B swapped on a DualSense. Codes follow libbloopair v1.1.0.
    const uint8_t mapping[]{2,4, 1,6, 0,3, 3,5, 13,7, 12,2, 10,10, 15,13, 14,9, 11,12};
    std::memcpy(response, mapping, sizeof(mapping));
    return mappingCount;
}
static int types[] = {31, 2, 1, -1};
static int WPADProbe(int channel, int *type) {
    assert(channel >= 0 && channel < 4);
    ++wpadProbes;
    *type = types[channel];
    return *type < 0 ? -1 : 0;
}
static uint8_t WPADGetBatteryLevel(int channel) { return channel ? 0xff : 3; }
static bool channelHandle(int channel, uint8_t &handle) {
    ++probes;
    assert(channel == expectedChannel);
    handle = 9;
    return true;
}
extern "C" int32_t __real_VPADRead(int chan, VPADStatus *out, uint32_t count, int *error) {
    ++reads;
    assert(chan == 0 && count == 1);
    if (level < 0) {
        *error = VPAD_READ_INVALID_CONTROLLER;
        return 0;
    }
    out->battery = level;
    *error = 0;
    return 1;
}
#include "system/Controllers.cpp"

// Distinct synthetic bit positions let the real WPadInput adapter run
// independently of the Wii U SDK. Each extension reads a different report.
struct GuiTrigger {
    enum : uint32_t {
        BUTTON_HOME = 1, BUTTON_A = 2, BUTTON_B = 4, BUTTON_X = 8, BUTTON_Y = 16,
        BUTTON_ZL = 32, BUTTON_ZR = 64, BUTTON_L = 128, BUTTON_R = 256,
        BUTTON_MINUS = 512, BUTTON_PLUS = 1024,
        BUTTON_LEFT = 1<<11, BUTTON_RIGHT = 1<<12, BUTTON_UP = 1<<13, BUTTON_DOWN = 1<<14,
        STICK_L_LEFT = 1<<15, STICK_L_RIGHT = 1<<16, STICK_L_UP = 1<<17, STICK_L_DOWN = 1<<18,
        STICK_R_LEFT = 1<<19, STICK_R_RIGHT = 1<<20, STICK_R_UP = 1<<21, STICK_R_DOWN = 1<<22
    };
};
#define DIRS(prefix, shift) prefix##LEFT = 1u << (shift), prefix##RIGHT = 2u << (shift), \
                            prefix##UP = 4u << (shift), prefix##DOWN = 8u << (shift)
#define COMMON(prefix) DIRS(prefix, 0), prefix##A=16, prefix##B=32, prefix##MINUS=64, prefix##PLUS=128, prefix##HOME=256
#define EXTRA(prefix) prefix##L=2048, prefix##R=4096, prefix##ZL=8192, prefix##ZR=16384
enum : uint32_t {
    COMMON(WPAD_BUTTON_), WPAD_BUTTON_1=512, WPAD_BUTTON_2=1024, DIRS(WPAD_NUNCHUK_STICK_EMULATION_,0),
    COMMON(WPAD_PRO_BUTTON_), WPAD_PRO_BUTTON_X=512, WPAD_PRO_BUTTON_Y=1024, EXTRA(WPAD_PRO_TRIGGER_),
    DIRS(WPAD_PRO_STICK_L_EMULATION_,15), DIRS(WPAD_PRO_STICK_R_EMULATION_,19),
    COMMON(WPAD_CLASSIC_BUTTON_), WPAD_CLASSIC_BUTTON_X=512, WPAD_CLASSIC_BUTTON_Y=1024, EXTRA(WPAD_CLASSIC_BUTTON_),
    DIRS(WPAD_CLASSIC_STICK_L_EMULATION_,15), DIRS(WPAD_CLASSIC_STICK_R_EMULATION_,19)
};
#undef EXTRA
#undef COMMON
#undef DIRS
struct GuiController {
    explicit GuiController(int channel) : chanIdx(channel) {}
    virtual bool update(int32_t, int32_t) = 0;
    struct Data {
        bool validPointer = false;
        int32_t x = 0, y = 0;
        float pointerAngle = 0;
        uint32_t buttons_h = 0, buttons_d = 0, buttons_r = 0;
    } data, lastData;
    int chanIdx;
};
struct KPADStatus {
    int error = 0, extensionType = 0, posValid = 0;
    struct { float x, y; } pos{}, angle{};
    uint32_t hold = 0;
    struct { uint32_t hold; int charging; } pro{}, classic{}, nunchuck{};
};
static KPADStatus packet;
static bool noReport;
static int irRequests;
static int KPADRead(int chan, KPADStatus *out, int count) {
    assert(chan == expectedChannel && count == 1);
    *out = packet;
    return noReport ? 0 : 1;
}
static void KPADEnableDPD(int channel) { assert(channel == expectedChannel); ++irRequests; }
#define LAUNCHIINE_WPAD_FIXTURE
#include "gui/WPadInput.h"
#undef LAUNCHIINE_WPAD_FIXTURE

using namespace Controllers;
using namespace std::literals;
static void wirelessSamples() {
    constexpr int remote = 0, classic = 2;
    constexpr uint32_t a = 1, right = 2;
    WirelessSamples pad;
    assert(pad.changed(remote));
    pad.read(remote, a);
    assert(!pad.pressed && !pad.released && pad.held == a && !pad.changed(remote));
    pad.read(remote, 0);
    assert(pad.released == a && !pad.pressed);
    pad.read(remote, a | right);
    assert(pad.pressed == (a | right));
    assert(!pad.missing() && !pad.missing());
    assert(!pad.pressed && !pad.released && pad.held == (a | right));
    pad.read(remote, a);
    assert(!pad.pressed && pad.released == right);
    assert(!pad.missing() && !pad.missing() && pad.missing());
    for (int i = 0; i < 1000; ++i) assert(pad.missing() && !pad.held && !pad.pressed && !pad.released);
    pad.read(remote, a);
    assert(!pad.pressed && pad.held == a);
    pad.read(remote, 0);
    pad.read(classic, a);
    assert(!pad.pressed && !pad.released && pad.changed(remote));
    pad.disconnect();
    assert(!pad.held && !pad.pressed && !pad.released && pad.changed(classic));
    pad.read(classic, a);
    assert(!pad.pressed);
    pad.read(classic, 0);
    pad.read(classic, a);
    assert(pad.pressed == a);
    assert(WirelessSamples::validPosition(1, -1.0f, 1.0f));
    assert(WirelessSamples::validPosition(2, 1.0f, -1.0f));
    for (int invalid : {-1, 0, 3}) assert(!WirelessSamples::validPosition(invalid, 0, 0));
    for (float invalid : {-1.01f, 1.01f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        assert(!WirelessSamples::validPosition(1, invalid, 0) && !WirelessSamples::validPosition(2, 0, invalid));
    }
    puts("Wireless samples, dropout, reconnect, extension changes and IR bounds PASS");
}

static void controllerTransitions() {
    using G = GuiTrigger;
    // Exercise all four slots, including an initially empty slot.
    for (int slot = 0; slot < 4; ++slot) {
        expectedChannel = slot;
        WPadInput pad(slot + 1);
        const auto step = [&] { return pad.update(1280, 720); };
        const auto discontinuity = [&] {
            assert(pad.takeDiscontinuity());
            assert(!pad.takeDiscontinuity());
        };
        const auto neutral = [&] { assert(!pad.data.buttons_d && !pad.data.buttons_r); };
        // A user-requested snapshot can happen between input polls.
        types[slot] = WPAD_EXT_CORE;
        disconnect(slot);
        activate(slot);
        assert(get(slot).connected && get(slot).remote);
        types[slot] = -1;
        assert(!step() && !pad.takeDiscontinuity() && !get(slot).connected);
        packet = {};
        types[slot] = packet.extensionType = WPAD_EXT_CORE;
        packet.posValid = 1;
        packet.pos = {0.5f, -0.5f};
        packet.angle = {0.0f, 1.0f};
        packet.hold = WPAD_BUTTON_A;
        assert(step() && pad.isWiiRemote() && pad.data.validPointer && !pad.lastData.validPointer);
        assert(pad.data.x == 320 && pad.data.y == 180 && pad.data.pointerAngle == 90.0f);
        discontinuity();
        neutral();
        packet.hold = WPAD_BUTTON_HOME;
        assert(step() && pad.data.buttons_d == G::BUTTON_HOME && !(pad.data.buttons_h & G::BUTTON_ZL));
        assert(!pad.takeDiscontinuity());
        packet.angle.x = std::numeric_limits<float>::quiet_NaN();
        assert(step() && pad.data.validPointer && pad.data.pointerAngle == 0.0f);
        packet.pos.y = std::numeric_limits<float>::infinity();
        assert(step() && !pad.data.validPointer && pad.data.x == WPadInput::OFF_SCREEN);
        discontinuity();
        assert(step() && !pad.takeDiscontinuity());
        packet.pos.y = 0;
        packet.hold = 0;
        assert(step() && pad.data.validPointer);
        packet.hold = WPAD_BUTTON_A;
        assert(step() && pad.data.buttons_d == G::BUTTON_A);
        activate(slot);
        assert(get(slot).remote);
        noReport = true;
        for (int n = 0; n < 2; ++n) {
            assert(step() && pad.data.validPointer && !pad.takeDiscontinuity());
            neutral();
        }
        noReport = false;
        packet.error = -1;
        assert(step() && !pad.data.validPointer && !pad.data.buttons_h && !get(slot).connected);
        discontinuity();
        assert(step() && !pad.takeDiscontinuity());
        packet.error = 0;
        assert(step() && pad.data.validPointer && !pad.lastData.validPointer);
        discontinuity();
        neutral();

        // The probe detects the plug before KPAD has its first report.
        noReport = true;
        types[slot] = WPAD_EXT_CLASSIC;
        assert(step() && !pad.isWiiRemote() && !pad.data.validPointer && !pad.data.buttons_h);
        discontinuity();
        noReport = false;
        packet.extensionType = WPAD_EXT_CLASSIC;
        packet.classic.hold = WPAD_CLASSIC_BUTTON_A;
        assert(step() && !pad.data.validPointer);
        discontinuity();
        neutral();
        packet.classic.hold = WPAD_CLASSIC_BUTTON_HOME;
        assert(step() && pad.data.buttons_d == G::BUTTON_HOME);
        activate(slot);
        assert(get(slot).name == "Classic Controller");
        packet.classic.hold = 0;
        assert(step());
        packet.hold = WPAD_BUTTON_HOME;
        packet.classic.hold = WPAD_CLASSIC_BUTTON_A;
        assert(step() && pad.data.buttons_d == (G::BUTTON_HOME | G::BUTTON_A));
        packet.hold = 0;

        types[slot] = -1;
        assert(!step() && !get(slot).connected && !pad.data.buttons_h && !pad.lastData.validPointer);
        discontinuity();
        assert(!step() && !pad.takeDiscontinuity());
        types[slot] = packet.extensionType = WPAD_EXT_PRO_CONTROLLER;
        packet.pro.hold = WPAD_PRO_BUTTON_A;
        assert(step() && !pad.isWiiRemote());
        discontinuity();
        neutral();
        packet.pro.hold = WPAD_PRO_BUTTON_HOME;
        assert(step() && pad.data.buttons_d == G::BUTTON_HOME);

        // Returning from HOME with A already held establishes a new baseline.
        pad.resetInput();
        discontinuity();
        neutral();
        assert(!pad.data.buttons_h && !pad.lastData.buttons_h);
        packet.pro.hold = WPAD_PRO_BUTTON_A;
        assert(step());
        discontinuity();
        neutral();
        packet.pro.hold = 0;
        assert(step());
        packet.pro.hold = WPAD_PRO_BUTTON_A;
        assert(step() && pad.data.buttons_d == G::BUTTON_A);

        types[slot] = packet.extensionType = WPAD_EXT_MPLUS_NUNCHUK;
        assert(step() && pad.isWiiRemote());
        discontinuity();
        neutral();
        packet.nunchuck.hold = WPAD_NUNCHUK_STICK_EMULATION_LEFT;
        assert(step() && pad.data.buttons_d == G::STICK_L_LEFT);
        // KPAD can detect an extension change before the probe does.
        packet.extensionType = WPAD_EXT_CLASSIC;
        packet.classic.hold = WPAD_CLASSIC_BUTTON_A;
        assert(step() && !pad.isWiiRemote() && !pad.lastData.buttons_h);
        discontinuity();
        neutral();
        packet.classic.hold = 0;
        assert(step());
        packet.classic.hold = WPAD_CLASSIC_BUTTON_A;
        assert(step() && !pad.data.buttons_h && !pad.data.buttons_d);
        types[slot] = 99;
        packet.extensionType = WPAD_EXT_CORE;
        packet.hold = 0;
        assert(step());
        packet.hold = WPAD_BUTTON_A;
        assert(step() && !pad.data.buttons_h && !pad.data.buttons_d);
        types[slot] = packet.extensionType = 99;
        assert(step() && !pad.isWiiRemote() && !pad.data.validPointer);
        activate(slot);
        assert(!get(slot).connected && !get(slot).remote);
        neutral();
        types[slot] = -1;
    }
    assert(irRequests == 12);
    puts("WPAD HOME routing, hotplug, extension boundaries and stale IR confirmation PASS");
}

static void labelRestoration() {
    version = 0x010100;
    info = 6;
    for (int slot = 0; slot < 4; ++slot) {
        expectedChannel = slot;
        WPadInput pad(slot + 1);
        auto sample = [&](int last, bool restored) {
            const auto before = probes, queries = wpadProbes;
            assert(pad.update(1280, 720) == (types[slot] >= 0));
            pad.takeDiscontinuity(); // Pointer invalidation is independent.
            assert(pad.restoreLabels(last) == restored);
            assert(!pad.restoreLabels(slot));
            assert(wpadProbes == queries + 1 + restored);
            assert(probes == before + (restored && types[slot] == WPAD_EXT_PRO_CONTROLLER));
        };
        packet = {};
        types[slot] = packet.extensionType = WPAD_EXT_PRO_CONTROLLER;
        model = int(Model::DualSense);
        mappingCount = 10;
        sample(-1, false);
        assert(!get(slot).connected);
        pad.resetInput();
        sample((slot + 1) % 4, false);
        sample(slot, false);
        assert(!get(slot).connected);
        pad.resetInput();
        sample(slot, true);
        assert(get(slot).name == "DualSense" && get(slot).key(Button::A) == "Cross"sv);

        // HOME or keyboard exit invalidates cached labels. Held input
        // on the first valid report must still restore them without an edge.
        pad.resetInput();
        assert(!get(slot).connected && !pad.restoreLabels(slot));
        packet.pro.hold = WPAD_PRO_BUTTON_A;
        packet.error = -1;
        sample(slot, false);
        packet.error = 0;
        sample(slot, true);
        assert(!pad.data.buttons_d && get(slot).name == "DualSense" && get(slot).key(Button::A) == "Cross"sv);
        for (int i = 0; i < 120; ++i) sample(slot, false);
        noReport = true;
        for (int i = 0; i < 5; ++i) sample(slot, false);
        assert(!get(slot).connected);
        noReport = false;
        model = int(Model::XboxSeries);
        mappingCount = -1;
        sample(slot, true);
        assert(get(slot).name == "Xbox Series" && get(slot).key(Button::A) == "B"sv);
        types[slot] = -1;
        sample(slot, false);
        types[slot] = WPAD_EXT_PRO_CONTROLLER;
        sample(slot, true);
        types[slot] = WPAD_EXT_CORE;
        sample(slot, false); // Old Pro packet.
        packet.extensionType = WPAD_EXT_CORE;
        packet.posValid = 1;
        sample(slot, true);
        assert(get(slot).remote && get(slot).key(Button::X) == "1"sv);
        packet.posValid = 0;
        sample(slot, false);
        types[slot] = packet.extensionType = 99;
        sample(slot, false);
        assert(!get(slot).connected);
        types[slot] = -1;
    }
    assert(opens == closes);
    puts("Wireless label recovery, model changes and one probe per active device PASS");
}

int main() {
    wirelessSamples();
    VPADStatus sample{};
    int error = -1;
    assert(__wrap_VPADRead(0,&sample,1,&error) == 1 && sample.battery == 5 && error == 0);
    refresh();
    assert(!gamePadDisconnected());
    assert(reads == 1 && get(-1).connected && get(-1).battery == "Battery 5/6");
    assert(opens == 1 && closes == 1 && probes == 1 && bloopairStatus() == "Bloopair 1.1.0");
    assert(get(0).name == "DualSense" && get(0).source == "Active mapping" && get(0).battery == "Battery 3/4");
    assert(get(0).key(Button::A) == "Cross"sv && get(0).key(Button::B) == "Circle"sv);
    assert(get(0).key(Button::X) == "Triangle"sv && get(0).key(Button::Y) == "Square"sv);
    assert(get(0).shortKey(Button::X) == "Tri"sv && get(0).key(Button::ZL) == "L2"sv);
    assert(get(1).name == "Classic Controller" && get(1).battery == "Battery unknown");
    assert(get(2).remote && get(2).key(Button::Y) == "2"sv && !get(3).connected);
    for (int i = 0; i < 100; ++i) activate(0);
    assert(opens == 1);
    disconnect(0);
    assert(!get(0).connected && get(0).key(Button::A) == "A"sv);
    mappingCount = 256;
    model = 0x31;
    observeCharging(0, true);
    activate(0);
    assert(get(0).battery == "Charging" && get(0).source == "Model defaults");
    assert(get(0).key(Button::A) == "B"sv && get(0).key(Button::B) == "A"sv);
    assert(get(0).key(Button::X) == "Y"sv && get(0).key(Button::Y) == "X"sv);
    // Failed and oversized requests permit model defaults. A successful
    // empty mapping means no assigned buttons.
    mappingCount = -4;
    refresh();
    assert(get(0).source == "Model defaults" && get(0).hasExitChord());
    mappingCount = 0;
    refresh();
    assert(get(0).source == "Partial mapping" && !get(0).hasExitChord());
    for (auto label : get(0).labels) assert(label == "?"sv);
    level = 0;
    __wrap_VPADRead(0,&sample,1,&error);
    activate(-1);
    assert(get(-1).battery == "Charging");
    info = 5;
    refresh();
    assert(get(0).source == "Wii U labels");
    const auto before = probes;
    for (int badVersion : {-1,-4, 0, 0x010200, 0x01000000}) {
        version = badVersion;
        refresh();
        assert(probes == before && get(0).source == "Wii U labels");
    }
    level = -1;
    assert(__wrap_VPADRead(0,&sample,1,&error) == 0 && error == VPAD_READ_INVALID_CONTROLLER);
    refresh();
    assert(gamePadDisconnected());
    assert(!get(-1).connected && opens == closes && probes == before);
    for (int channel : {-9, 4, 9}) {
        activate(channel);
        disconnect(channel);
        assert(!get(channel).connected);
    }
    Device pad;
    const uint8_t partial[]{2,4, 2,6, 3,6, 99,3, 1,5};
    identify(pad,Model::DS4,partial,5);
    assert(pad.source == "Partial mapping" && !pad.hasExitChord());
    assert(pad.key(Button::A) == "?"sv && pad.key(Button::B) == "?"sv);
    assert(pad.key(Button::X) == "?"sv && pad.key(Button::Y) == "Circle"sv);
    const uint8_t missingBack[]{2,4};
    identify(pad,Model::DS4,missingBack,1);
    assert(pad.key(Button::A) == "Cross"sv && pad.key(Button::B) == "?"sv);
    assert(!pad.hasExitChord());
    const uint8_t duplicateTarget[]{2,4, 0,4, 3,6};
    identify(pad,Model::DS4,duplicateTarget,3);
    assert(pad.key(Button::A) == "?"sv && pad.key(Button::B) == "Square"sv);
    const uint8_t invalidSource[]{255,4, 1,6, 0,255};
    identify(pad,Model::DS4,invalidSource,3);
    assert(pad.key(Button::A) == "?"sv && pad.key(Button::B) == "Circle"sv);
    const uint8_t xbox[]{8,4, 9,6, 6,3, 7,5, 16,7, 15,2, 13,10, 5,13, 4,9, 14,12, 32,32};
    identify(pad,Model::XboxSeries,xbox,11);
    assert(pad.source == "Active mapping" && pad.hasExitChord());
    assert(pad.key(Button::X) == "Y"sv && pad.key(Button::Y) == "X"sv);
    assert(pad.key(Button::A) == "B"sv && pad.key(Button::B) == "A"sv);
    const uint8_t mapped[]{5,4, 4,6};
    identify(pad,Model::SwitchPro,mapped,2);
    assert(pad.key(Button::A) == "B"sv && pad.key(Button::B) == "A"sv);
    identify(pad,Model::DS3,nullptr,0);
    assert(pad.key(Button::Plus) == "Start"sv && pad.key(Button::Minus) == "Select"sv);
    identify(pad,static_cast<Model>(255),mapped,2);
    assert(pad.source == "Wii U labels" && pad.key(Button::A) == "A"sv);
    assert(pad.key(Button::Count) == "?"sv);
    puts("Controller snapshots, live mappings, fallback labels and battery samples PASS");
    controllerTransitions();
    labelRestoration();
}
