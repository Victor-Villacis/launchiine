// Exercise the real account queries, image conversion and boot-marker reader.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "menu/ProfileHandoff.h"

namespace {
    unsigned sessions = 0, allocations = 0, reads = 0;
    std::string marker;
    std::vector<uint8_t> imageSlots;
    bool failInit = false;
    bool missingBuffer = false;
    bool flushed = false;
    int64_t boot = 100000;
}

using OSTime = int64_t;
OSTime OSGetTime() { return boot + 4; }
OSTime OSGetSystemTime() { return 4; }
OSTime OSSecondsToTicks(unsigned seconds) { return 1000 * seconds; }

void *memalign(size_t alignment, size_t size) {
    ++allocations;
    assert(alignment == 64 && size % 64 == 0);
    void *buffer = nullptr;
    if (!missingBuffer) assert(posix_memalign(&buffer, alignment, size) == 0);
    return buffer;
}
void DCFlushRange(void *bytes, size_t size) {
    assert(!flushed && reinterpret_cast<uintptr_t>(bytes) % 64 == 0 && size == 0x10040);
    flushed = true;
}
void DCInvalidateRange(void *, size_t) {
    assert(flushed);
    flushed = false;
}

namespace FSUtils {
    int LoadFileToMem(const char *, uint8_t **out, uint32_t *size, uint32_t limit) {
        ++reads;
        assert(limit == 18);
        if (marker.empty() || marker.size() > limit) return -1;
        *size = marker.size();
        *out = static_cast<uint8_t *>(std::malloc(*size));
        std::memcpy(*out, marker.data(), *size);
        return *size;
    }
    bool CreateSubfolder(const char *) { return true; }
    int saveBufferToFile(const char *, const void *bytes, uint32_t size) {
        marker.assign(static_cast<const char *>(bytes), size);
        return size;
    }
}

namespace nn::act {
    struct Result {
        bool ok;
        bool IsSuccess() const { return ok; }
    };
    constexpr size_t MiiNameSize = 11;
    uint8_t selected = 5, primary = 12;
    uint32_t persistent = 1234;
    Result Initialize() {
        assert(sessions == 0);
        if (failInit) return {false};
        ++sessions;
        return {true};
    }
    Result Finalize() {
        assert(sessions == 1);
        --sessions;
        return {true};
    }
    bool IsSlotOccupied(uint8_t slot) {
        assert(sessions && slot >= 1 && slot <= 12);
        return slot == 1 || slot == 5 || slot == 12;
    }
    uint8_t GetDefaultAccount() { assert(sessions); return primary; }
    uint8_t GetSlotNo() { assert(sessions); return selected; }
    uint32_t GetPersistentId() { assert(sessions); return persistent; }
    bool IsNetworkAccountEx(uint8_t slot) { assert(sessions); return slot == 5; }
    Result GetMiiNameEx(int16_t *name, uint8_t slot) {
        assert(sessions);
        name[0] = 'A';
        return {slot != 12};
    }
    Result GetMiiImageEx(size_t *size, uint8_t *out, size_t capacity, int, uint8_t slot) {
        assert(sessions && flushed && capacity >= 22);
        imageSlots.push_back(slot);
        // A one-pixel TGA per slot. Slot 12 reports an impossible byte count.
        *size = slot == 12 ? capacity + 1 : 22;
        out[2] = 2;
        out[12] = out[14] = 1;
        out[16] = 32;
        out[18] = slot;
        return {true};
    }
}

#define DEBUG_FUNCTION_LINE(...) ((void) 0)
#define DEBUG_FUNCTION_LINE_VERBOSE(...) ((void) 0)
#include "utils/TgaUtils.cpp"
#include "game/Accounts.cpp"

static void checkProfileHandoff() {
    using namespace ProfileHandoff;
    assert(staysOnCurrentUser(5, 5) && staysOnCurrentUser(12, 12));
    assert(!staysOnCurrentUser(0, 0) && !staysOnCurrentUser(13, 13));
    assert(!staysOnCurrentUser(5, 12) && !staysOnCurrentUser(5, 0));
    unsigned requests = 0, returns = 0;
    const auto open = [&] { ++requests; };
    const auto back = [&] { ++returns; };
    auto menu = confirm(open, back);
    assert(menu.size() == 2 && menu.label(0) == "Open Wii U Menu" && menu.label(1) == "Back to users");
    assert(!requests && !returns);
    menu.take(1)();
    assert(!menu.take(0) && !requests && returns == 1);
    confirm(open, back).back();
    assert(!requests && returns == 2);
    confirm(open, back).take(0)();
    assert(requests == 1 && returns == 2);
    auto blocked = failed("Missing helper", back);
    assert(blocked.detail == "Missing helper" && blocked.size() == 1);
    blocked.take(0)();
    assert(returns == 3 && requests == 1 && marker.empty() && !sessions);
    // Recovery remains usable without the account service. A failed
    // original-menu request stays visible and requires an explicit retry.
    unsigned scans = 0;
    const auto scan = [&] { ++scans; };
    for (const bool manual : {false, true}) {
        auto choose = recovery(manual, "", scan, open, back);
        assert(choose.size() == 2 && choose.label(0) == "Continue with active user");
        assert(choose.label(1) == "Original Wii U Menu");
        const auto before = scans;
        choose.back();
        assert(scans == before);
        recovery(manual, "", scan, open, back).take(1)();
        assert(scans == before);
        auto retry = recovery(manual, "Missing helper", scan, open, back);
        assert(retry.detail == "Missing helper" && retry.back);
        retry.take(0)();
        assert(!retry.take(0) && scans == before + 1);
    }
    assert(requests == 3 && returns == 5 && scans == 2 && marker.empty() && !sessions);
}

static void checkUnavailableUser() {
    using namespace ProfileHandoff;
    const auto users = Accounts::list(Accounts::Images::None);
    auto active = Accounts::currentIdentity();
    assert(active.active() && active.slot == 5 && !active.unselected);
    assert(canPick(active, active, users) && !canPick(active, active, {}));
    auto missing = users;
    missing.erase(missing.begin() + 1);
    assert(!canPick(active, active, missing));

    failInit = true;
    const auto failed = Accounts::currentIdentity();
    assert(!failed.active() && !failed.unselected && !canPick(active, failed, users));
    failInit = false;
    assert(canPick(failed, Accounts::currentIdentity(), users));
    for (auto slot : {0, 3, 13, 255}) {
        nn::act::selected = slot;
        const auto unknown = Accounts::currentIdentity();
        assert(!unknown.active() && unknown.unselected == (slot == 0));
        assert(!canPick(active, unknown, users));
    }
    nn::act::selected = 5;
    for (auto id : {0u, UINT32_MAX, 1235u}) {
        nn::act::persistent = id;
        const auto changed = Accounts::currentIdentity();
        assert(changed.active() == (id == 1235u));
        assert(!canPick(active, changed, users));
    }
    nn::act::persistent = 1234;
    unsigned checked = 0, native = 0;
    auto retry = [&] { ++checked; };
    auto original = [&] { ++native; };
    auto initial = unavailable(true, "", retry, original);
    assert(initial.detail != unavailable(false, "", retry, original).detail);
    initial.take(1)();
    auto blocked = unavailable(true, "Missing helper", retry, original);
    assert(blocked.detail == "Missing helper" && blocked.size() == 2);
    blocked.back();
    unavailable(false, "", retry, original).take(0)();
    assert(checked == 2 && native == 1 && !sessions && marker.empty() && !reads && !allocations);
}

int main() {
    checkProfileHandoff();
    checkUnavailableUser();
    using Accounts::Images;
    // No ACT call or Finalize is valid after an unsuccessful Initialize.
    failInit = true;
    for (auto mode : {Images::None, Images::CurrentOnly, Images::All}) {
        assert(Accounts::list(mode).empty());
    }
    assert(Accounts::currentSlot() == 0 && Accounts::currentPersistentId() == 0);
    assert(Accounts::defaultSlot() == 0 && !Accounts::shouldAskAtStart());
    assert(!sessions && !allocations && !reads && imageSlots.empty());
    // A transient failure must not poison later account lookups.
    failInit = false;
    assert(Accounts::currentSlot() == 5 && Accounts::currentPersistentId() == 1234);
    assert(Accounts::defaultSlot() == 12 && !sessions);
    const auto names = Accounts::list(Images::None);
    assert(names.size() == 3 && !allocations && imageSlots.empty());
    assert(names[0].name == "A" && names[1].isNetwork && names[2].isDefault && names[2].name == "User 12");
    const auto current = Accounts::list(Images::CurrentOnly);
    assert(current.size() == 3 && allocations == 1 && imageSlots == std::vector<uint8_t>{5});
    assert(current[0].miiTga.empty() && current[1].miiTga.at(18) == 5 && current[2].miiTga.empty());
    imageSlots.clear();
    const auto picker = Accounts::list();
    assert(picker.size() == 3 && allocations == 2 && (imageSlots == std::vector<uint8_t>{1, 5, 12}));
    assert(picker[0].miiTga.at(18) == 1 && picker[1].miiTga.at(18) == 5 && picker[2].miiTga.empty());
    imageSlots.clear();
    nn::act::selected = 0;
    assert(Accounts::list(Images::CurrentOnly).size() == 3 && allocations == 2 && imageSlots.empty());
    missingBuffer = true;
    assert(Accounts::list().size() == 3 && allocations == 3 && imageSlots.empty());
    assert(!flushed && !sessions);

    assert(!Accounts::shouldAskAtStart() && reads == 0);
    nn::act::primary = 0;
    assert(Accounts::shouldAskAtStart());
    Accounts::rememberChosenThisBoot();
    assert(marker.size() == 17 && !Accounts::shouldAskAtStart());
    marker.pop_back();
    assert(!Accounts::shouldAskAtStart());
    marker += "\r\n";
    boot += 4999;
    assert(!Accounts::shouldAskAtStart());
    ++boot;
    assert(Accounts::shouldAskAtStart());
    for (auto bad : {"0000000000019A28extra", "0000000000019A28x", "FFFFFFFFFFFFFFFF", "8000000000000000", "19A28"}) {
        marker = bad;
        assert(Accounts::shouldAskAtStart());
    }
    assert(!sessions);
    std::puts("Accounts PASS (native handoff and recovery, ACT unavailable and retry, current user, text-only and full Mii images, bounded boot markers)");
}
