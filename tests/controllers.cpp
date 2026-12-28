// Exercise the actual controller adapter with synthetic WPAD and Bloopair responses.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <limits>
#include "gui/WPadInput.h"

using IOSHandle = int;
using IOSOpenMode = int;
using WPADChan = int;
using WPADExtensionType = int;
using VPADChan = int;
using VPADReadError = int;
struct VPADStatus { uint8_t battery; };
struct IOSVec { void *vaddr; uint32_t len; void *paddr; };
enum { VPAD_CHAN_0 = 0, VPAD_READ_INVALID_CONTROLLER = -2, WPAD_EXT_CLASSIC = 2, WPAD_EXT_MPLUS_CLASSIC = 7,
       WPAD_EXT_NUNCHUK = 1, WPAD_EXT_MPLUS_NUNCHUK = 6, WPAD_EXT_PRO_CONTROLLER = 31 };

static unsigned opens, closes, probes, reads;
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
static int WPADProbe(int channel, int *type) {
    assert(channel >= 0 && channel < 4);
    const int types[] = {31, 2, 1, -1};
    *type = types[channel];
    return channel == 3 ? -1 : 0;
}
static uint8_t WPADGetBatteryLevel(int channel) { return channel ? 0xff : 3; }
static bool channelHandle(int channel, uint8_t &handle) {
    ++probes;
    assert(channel == 0);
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

int main() {
    wirelessSamples();
    VPADStatus sample{};
    int error = -1;
    assert(__wrap_VPADRead(0,&sample,1,&error) == 1 && sample.battery == 5 && error == 0);
    refresh();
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
}
