#pragma once

#include "TitleId.h"
#include <string>
#include <string_view>

// Search hints only. Product codes can belong to a donor title, so these
// aliases must never control launch behavior, storage placement or the account used.
namespace SearchTags {
    inline std::string_view platform(uint64_t title, uint32_t appType, std::string_view code) {
        if (isHomebrewTitle(title)) return "homebrew app";
        if (isSystemTitleId(title)) return "system";
        if (!isCatalogTitleId(title)) return {};
        if (appType == 0x8000002e) return "wii vwii";
        if (code.size() < 10 || (code.substr(0, 6) != "WUP-P-" && code.substr(0, 6) != "WUP-N-")) return "wiiu";
        switch (code[6]) {
            case 'V':
                return "wii vwii";
            case 'F':
                return "vc virtual console nes famicom";
            case 'J':
                return "vc virtual console snes super nintendo";
            case 'N':
                return "vc virtual console n64 nintendo 64";
            case 'D':
                return "vc virtual console nds nintendo ds";
            case 'P':
                if (code[7] == 'N' || code[7] == 'P') return "vc virtual console tg16 turbografx 16";
                if (code[7] >= 'A' && code[7] <= 'D') return "vc virtual console gba game boy advance";
                return "vc virtual console";
            default:
                return "wiiu";
        }
    }

    template<class Game>
    std::string forGame(const Game &info) {
        std::string tags(platform(info.titleId, info.appType, info.productCode));
        // "Virtual Console" is also a platform alias, so use a dedicated
        // internal-storage token for the @console filter.
        const std::string_view location = storageLabel(info);
        if (location == "Console") tags += " internal console";
        else if (!location.empty()) {
            tags += " ";
            tags += location;
        }
        return tags;
    }
} // namespace SearchTags
