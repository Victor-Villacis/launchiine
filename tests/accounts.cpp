// Exercise the real account queries, image conversion and boot-marker reader.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
    unsigned sessions = 0, allocations = 0, reads = 0;
    std::string marker;
    std::vector<uint8_t> imageSlots;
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
    constexpr unsigned MiiNameSize = 10;
    uint8_t selected = 5, primary = 12;
    void Initialize() { assert(sessions == 0); ++sessions; }
    void Finalize() { assert(sessions == 1); --sessions; }
    bool IsSlotOccupied(uint8_t slot) {
        assert(sessions && slot >= 1 && slot <= 12);
        return slot == 1 || slot == 5 || slot == 12;
    }
    uint8_t GetDefaultAccount() { assert(sessions); return primary; }
    uint8_t GetSlotNo() { assert(sessions); return selected; }
    uint32_t GetPersistentId() { assert(sessions); return 1234; }
    bool IsNetworkAccountEx(uint8_t slot) { return slot == 5; }
    Result GetMiiNameEx(int16_t *name, uint8_t slot) {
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
    Result LoadConsoleAccount(uint8_t slot, int, void *, bool) { return {IsSlotOccupied(slot)}; }
}

#define DEBUG_FUNCTION_LINE(...) ((void) 0)
#define DEBUG_FUNCTION_LINE_VERBOSE(...) ((void) 0)
#include "utils/TgaUtils.cpp"
#include "game/Accounts.cpp"

int main() {
    using Accounts::Images;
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
    std::puts("Accounts PASS (current user, text-only and full Mii images, bounded boot markers)");
}
