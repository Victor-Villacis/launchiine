#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>

// The menu builds both screens from one theme. Saving only changes the
// preference for the next startup in sd:/wiiu/launchiine/theme.txt.
namespace Theme {
    enum class Id {
        Light,
        Dark,
        Midnight,
        Retro90s
    };

    enum class Typeface { Automatic,
                          Classic,
                          Atkinson };

    // Automatic preserves the existing custom SD font preference.
    Typeface typeface();
    const char *typefaceName(Typeface face);
    bool saveTypeface(Typeface face);

    void load();
    Id current();
    const char *name(Id id);
    bool isDark();
    bool illustrated();
    bool save(Id id);

    // Callers use the base asset name. Midnight and Retro 90s fall back
    // to dark artwork, then the original asset, when a variant is absent.
    std::string resourceName(const char *name);
    const char *infoBackground();

    glm::vec4 textStrong();
    glm::vec4 text();
    glm::vec4 textMuted();
    glm::vec4 textFaint();
    glm::vec4 labelGlow();
    glm::vec4 particles();
    glm::vec4 updateText();
    glm::vec4 accent();

    // The account picker consumes RGBA bytes instead of floating-point colors.
    void pickerBackground(uint8_t rgba[4]);
    void pickerPlaceholder(uint8_t rgba[4]);
} // namespace Theme
