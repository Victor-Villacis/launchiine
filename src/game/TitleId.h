#pragma once

#include <cstdint>

//! Homebrew (.rpx/.wuhb in sd:/wiiu/apps) added by the Aroma homebrew_on_menu plugin
static inline bool isHomebrewTitle(uint64_t titleId) {
    return (titleId >> 32) == 0x0005000F;
}

//! System Settings, eShop, Miiverse, ... (00050010, 00050030)
static inline bool isSystemTitleId(uint64_t titleId) {
    uint32_t upper = titleId >> 32;
    return upper == 0x00050010 || upper == 0x00050030;
}

inline bool isCatalogTitleId(uint64_t titleId) {
    const auto type = titleId >> 32;
    return type == 0x00050000 || type == 0x00050002; // games and demos
}
