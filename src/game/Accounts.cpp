#include "Accounts.h"
#include "fs/FSUtils.h"
#include "utils/TgaUtils.h"
#include "utils/logger.h"
#include <charconv>
#include <coreinit/cache.h>
#include <coreinit/time.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <nn/act.h>

namespace {
    constexpr const char *SETTINGS_DIR = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *BOOT_FILE    = "fs:/vol/external01/wiiu/launchiine/accountChosen.txt";
    constexpr uint8_t MAX_SLOTS        = 12;

    //! the system time at which the console was turned on, in OSTime ticks
    OSTime bootTime() {
        return OSGetTime() - OSGetSystemTime();
    }

    std::string utf16ToUtf8(const int16_t *str, size_t maxLen) {
        std::string out;
        for (size_t i = 0; i < maxLen && str[i] != 0; ++i) {
            uint32_t cp = (uint16_t) str[i];
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < maxLen) {
                uint32_t low = (uint16_t) str[i + 1];
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    ++i;
                }
            }
            if (cp < 0x80) {
                out += (char) cp;
            } else if (cp < 0x800) {
                out += (char) (0xC0 | (cp >> 6));
                out += (char) (0x80 | (cp & 0x3F));
            } else if (cp < 0x10000) {
                out += (char) (0xE0 | (cp >> 12));
                out += (char) (0x80 | ((cp >> 6) & 0x3F));
                out += (char) (0x80 | (cp & 0x3F));
            } else {
                out += (char) (0xF0 | (cp >> 18));
                out += (char) (0x80 | ((cp >> 12) & 0x3F));
                out += (char) (0x80 | ((cp >> 6) & 0x3F));
                out += (char) (0x80 | (cp & 0x3F));
            }
        }
        return out;
    }

    struct ActSession {
        const bool ready = nn::act::Initialize().IsSuccess();

        ActSession() {
            if (!ready) DEBUG_FUNCTION_LINE("ACT initialization failed");
        }
        ActSession(const ActSession &) = delete;
        ActSession &operator=(const ActSession &) = delete;
        ~ActSession() {
            if (ready) nn::act::Finalize();
        }
    };
} // namespace

std::vector<Accounts::Account> Accounts::list(Images images) {
    ActSession act;
    if (!act.ready) return {};
    std::vector<Account> result;
    const auto defaultSlot = nn::act::GetDefaultAccount();
    const auto current     = images == Images::CurrentOnly ? nn::act::GetSlotNo() : 0;
    const bool wantImages  = images == Images::All || (current > 0 && current <= MAX_SLOTS);

    //! GetMiiImageEx writes by DMA: 0x40 aligned buffer with a 0x40 multiple size
    constexpr uint32_t IMAGE_BUFFER_SIZE = 0x10040;
    auto *imageBuffer                    = wantImages ? (uint8_t *) memalign(0x40, IMAGE_BUFFER_SIZE) : nullptr;

    for (uint8_t slot = 1; slot <= MAX_SLOTS; slot++) {
        if (!nn::act::IsSlotOccupied(slot)) {
            continue;
        }
        Account account;
        account.slot      = slot;
        account.isDefault = slot == defaultSlot;
        account.isNetwork = nn::act::IsNetworkAccountEx(slot);

        int16_t name[nn::act::MiiNameSize + 1] = {};
        if (nn::act::GetMiiNameEx(name, slot).IsSuccess()) {
            account.name = utf16ToUtf8(name, nn::act::MiiNameSize);
        }
        if (account.name.empty()) {
            account.name = "User " + std::to_string(slot);
        }

        if (imageBuffer && (images == Images::All || slot == current)) {
            //! the image is written by IOS behind the CPU cache: no dirty lines may be written
            //! back over it later and no stale lines may be read afterwards
            memset(imageBuffer, 0, IMAGE_BUFFER_SIZE);
            DCFlushRange(imageBuffer, IMAGE_BUFFER_SIZE);
            size_t imageSize = 0;
            auto res         = nn::act::GetMiiImageEx(&imageSize, imageBuffer, IMAGE_BUFFER_SIZE, 0, slot);
            DCInvalidateRange(imageBuffer, IMAGE_BUFFER_SIZE);
            if (res.IsSuccess() && imageSize > 0 && imageSize <= IMAGE_BUFFER_SIZE) {
                DEBUG_FUNCTION_LINE_VERBOSE("Slot %u: Mii TGA header %02X %02X %02X | %ux%u %u bpp, descriptor %02X", slot, imageBuffer[0], imageBuffer[1], imageBuffer[2],
                                            imageBuffer[12] | (imageBuffer[13] << 8), imageBuffer[14] | (imageBuffer[15] << 8), imageBuffer[16], imageBuffer[17]);
                if (!sanitizeTga(imageBuffer, imageSize, account.miiTga)) {
                    DEBUG_FUNCTION_LINE("Slot %u: Mii image is not a supported TGA (%u bytes)", slot, (uint32_t) imageSize);
                    account.miiTga.clear();
                }
            } else {
                DEBUG_FUNCTION_LINE("Slot %u: no Mii image (%08X)", slot, (unsigned) ((NNResult) res).value);
            }
        }

        DEBUG_FUNCTION_LINE("Account slot %u%s, Mii image %u bytes", slot, account.isDefault ? " (default)" : "",
                            (uint32_t) account.miiTga.size());
        result.push_back(std::move(account));
    }
    free(imageBuffer);
    return result;
}

uint8_t Accounts::currentSlot() {
    ActSession act;
    return act.ready ? nn::act::GetSlotNo() : 0;
}

Accounts::Identity Accounts::currentIdentity() {
    ActSession act;
    if (!act.ready) return {};
    const auto slot = nn::act::GetSlotNo();
    if (!slot) return {0, 0, true};
    if (slot > MAX_SLOTS || !nn::act::IsSlotOccupied(slot)) return {};
    const auto id = nn::act::GetPersistentId();
    if (!id || id == UINT32_MAX) return {};
    return {slot, id};
}

uint32_t Accounts::currentPersistentId() {
    return currentIdentity().persistentId;
}

uint8_t Accounts::defaultSlot() {
    ActSession act;
    return act.ready ? nn::act::GetDefaultAccount() : 0;
}

bool Accounts::shouldAskAtStart() {
    // An unavailable service cannot tell us whether the console has a default user.
    {
        ActSession act;
        if (!act.ready || nn::act::GetDefaultAccount() != 0) return false;
    }
    //! the menu restarts after every game; only ask once per boot
    uint8_t *buffer = nullptr;
    uint32_t size   = 0;
    // A boot marker is a 16-digit hexadecimal timestamp. Bound the SD
    // read before allocation and ask again on truncated or invalid input.
    if (FSUtils::LoadFileToMem(BOOT_FILE, &buffer, &size, 18) <= 0 || !buffer) return true;
    const auto *begin    = reinterpret_cast<const char *>(buffer);
    const bool validSize = size == 16 || (size == 17 && begin[16] == '\n') ||
                           (size == 18 && begin[16] == '\r' && begin[17] == '\n');
    uint64_t saved   = 0;
    const bool valid = validSize && std::from_chars(begin, begin + 16, saved, 16).ptr == begin + 16;
    free(buffer);
    if (!valid) return true;
    const auto now  = static_cast<uint64_t>(bootTime());
    const auto diff = saved > now ? saved - now : now - saved;
    return diff >= static_cast<uint64_t>(OSSecondsToTicks(5));
}

void Accounts::rememberChosenThisBoot() {
    char text[32];
    int len = snprintf(text, sizeof(text), "%016llX\n", (unsigned long long) bootTime());
    FSUtils::CreateSubfolder(SETTINGS_DIR);
    FSUtils::saveBufferToFile(BOOT_FILE, text, len);
}
