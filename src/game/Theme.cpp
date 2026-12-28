#include "Theme.h"
#include "fs/FSUtils.h"
#include "resources/Resources.h"
#include "utils/logger.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace Theme {
    namespace {
        constexpr const char *SETTINGS_DIR = "fs:/vol/external01/wiiu/launchiine";
        struct Preference {
            const char *file;
            const char *stage;
            const char *previous;
        };
        constexpr Preference THEME{"fs:/vol/external01/wiiu/launchiine/theme.txt",
                                   "fs:/vol/external01/wiiu/launchiine/theme.tmp",
                                   "fs:/vol/external01/wiiu/launchiine/theme.prev"};
        constexpr Preference FONT{"fs:/vol/external01/wiiu/launchiine/typeface.txt",
                                  "fs:/vol/external01/wiiu/launchiine/typeface.tmp",
                                  "fs:/vol/external01/wiiu/launchiine/typeface.prev"};
        struct Face {
            Typeface id;
            const char *key;
            const char *name;
        };
        constexpr Face faces[] = {{Typeface::Automatic, "automatic", "Automatic"},
                                  {Typeface::Classic, "classic", "Classic"},
                                  {Typeface::Atkinson, "atkinson", "Atkinson Hyperlegible"}};
        const Face *activeFace = &faces[0];

        glm::vec4 rgb(uint32_t color) {
            return glm::vec4(((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f, 1.0f);
        }

        struct Style {
            Id id;
            const char *key;
            const char *label;
            glm::vec4 strong, body, muted, faint;
            glm::vec4 glow, bubbles, update, highlight;
            uint8_t background[4], placeholder[4];
        };

        const Style styles[] = {
                {Id::Light, "light", "Light", glm::vec4(0.22f, 0.24f, 0.26f, 1.0f), glm::vec4(0.25f, 0.27f, 0.29f, 1.0f), glm::vec4(0.42f, 0.45f, 0.48f, 1.0f), glm::vec4(0.5f, 0.53f, 0.56f, 1.0f), glm::vec4(1.0f, 1.0f, 1.0f, 1.0f), glm::vec4(0.66f, 0.75f, 0.82f, 1.0f), glm::vec4(0.9f, 0.45f, 0.0f, 1.0f), glm::vec4(0.45f, 0.85f, 1.0f, 1.0f), {240, 243, 246, 250}, {210, 216, 222, 255}},
                {Id::Dark, "dark", "Dark", glm::vec4(0.92f, 0.93f, 0.95f, 1.0f), glm::vec4(0.84f, 0.86f, 0.88f, 1.0f), glm::vec4(0.64f, 0.67f, 0.70f, 1.0f), glm::vec4(0.52f, 0.55f, 0.58f, 1.0f), glm::vec4(0.08f, 0.09f, 0.10f, 1.0f), glm::vec4(0.26f, 0.31f, 0.37f, 1.0f), glm::vec4(0.9f, 0.45f, 0.0f, 1.0f), glm::vec4(0.45f, 0.85f, 1.0f, 1.0f), {22, 24, 27, 250}, {58, 62, 68, 255}},
                {Id::Midnight, "midnight", "Midnight", rgb(0xF5FBFF), rgb(0xE0F1FF), rgb(0xB5D9F4), rgb(0x91B2D4), rgb(0x09152B), rgb(0x315E86), rgb(0xFFE18A), rgb(0x56E7FF), {9, 21, 43, 250}, {32, 63, 96, 255}},
                {Id::Retro90s, "retro90s", "Retro 90s", rgb(0xFFF3DA), rgb(0xFFE7CF), rgb(0xE4C5F6), rgb(0xD9AED8), rgb(0x211437), rgb(0x744A90), rgb(0xFFBF9C), rgb(0xFFDB59), {33, 20, 55, 250}, {87, 54, 111, 255}}};

        const Style *active = &styles[0];

        const Style *findStyle(Id id) {
            for (const auto &style : styles) {
                if (style.id == id) {
                    return &style;
                }
            }
            return nullptr;
        }

        template<typename T, size_t N>
        const T &parse(std::string_view value, const T (&choices)[N]) {
            const auto first = value.find_first_not_of(" \t\r\n");
            if (first != std::string_view::npos) {
                value = value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
                for (const auto &item : choices) {
                    if (value == item.key) {
                        return item;
                    }
                }
            }
            return choices[0];
        }

        enum class Read { Missing,
                          Present,
                          Failed };

        Read readPreference(const char *path, std::string &text) {
            uint8_t *buffer   = nullptr;
            uint32_t size     = 0;
            errno             = 0;
            const auto result = FSUtils::LoadFileToMem(path, &buffer, &size, 128);
            if (result < 0 || !buffer) {
                return result == -1 && errno == ENOENT ? Read::Missing : Read::Failed;
            }
            text.assign(reinterpret_cast<const char *>(buffer), size);
            free(buffer);
            return Read::Present;
        }

        // A FAT driver may reject rename-overwrite. Keep the old setting
        // reachable under either name until the verified new file is in place.
        bool replacePreference(const Preference &pref, bool hasCurrent) {
            if (hasCurrent) {
                if (remove(pref.previous) != 0 && errno != ENOENT) {
                    return false;
                }
                if (rename(pref.file, pref.previous) != 0) {
                    return false;
                }
            }
            if (rename(pref.stage, pref.file) != 0) {
                if (hasCurrent) {
                    rename(pref.previous, pref.file);
                }
                return false;
            }
            remove(pref.previous);
            return true;
        }

        std::string loadPreference(const Preference &pref) {
            std::string value;
            if (readPreference(pref.file, value) == Read::Missing) readPreference(pref.previous, value);
            return value;
        }

        bool savePreference(const Preference &pref, const char *key) {
            if (!FSUtils::CreateSubfolder(SETTINGS_DIR)) return false;
            std::string check;
            const auto currentFile = readPreference(pref.file, check);
            if (currentFile == Read::Failed) {
                return false;
            }
            std::string value = std::string(key) + "\n";
            if (currentFile == Read::Present && check == value) {
                return true;
            }
            if (FSUtils::saveBufferToFile(pref.stage, value.data(), value.size()) != (int32_t) value.size() ||
                readPreference(pref.stage, check) != Read::Present || check != value || !replacePreference(pref, currentFile == Read::Present)) {
                remove(pref.stage);
                return false;
            }
            return true;
        }

        std::string variant(const char *file) {
            if (active->id == Id::Light) {
                return {};
            }
            auto candidate = std::string(active->key) + "_" + file;
            return Resources::HasFile(candidate.c_str()) ? candidate : "";
        }
    } // namespace

    void load() {
        active     = &parse(loadPreference(THEME), styles);
        activeFace = &parse(loadPreference(FONT), faces);
        DEBUG_FUNCTION_LINE("Theme: %s", active->key);
    }

    Id current() {
        return active->id;
    }

    const char *name(Id id) {
        const auto *style = findStyle(id);
        return style ? style->label : styles[0].label;
    }

    bool isDark() {
        return active->id != Id::Light;
    }

    bool illustrated() {
        return active->id == Id::Midnight || active->id == Id::Retro90s;
    }

    bool save(Id id) {
        const auto *style = findStyle(id);
        return style && savePreference(THEME, style->key);
    }

    Typeface typeface() {
        return activeFace->id;
    }

    const char *typefaceName(Typeface face) {
        for (const auto &item : faces)
            if (item.id == face) return item.name;
        return faces[0].name;
    }

    bool saveTypeface(Typeface face) {
        for (const auto &item : faces)
            if (item.id == face) return savePreference(FONT, item.key);
        return false;
    }

    std::string resourceName(const char *file) {
        if (!file || !*file) {
            return {};
        }
        auto themed = variant(file);
        if (!themed.empty()) {
            return themed;
        }
        if (illustrated()) {
            auto dark = std::string("dark_") + file;
            if (Resources::HasFile(dark.c_str())) {
                return dark;
            }
        }
        return file;
    }

    const char *infoBackground() {
        return variant("infoBackground.png").empty() ? "background.png" : "infoBackground.png";
    }

    glm::vec4 textStrong() { return active->strong; }
    glm::vec4 text() { return active->body; }
    glm::vec4 textMuted() { return active->muted; }
    glm::vec4 textFaint() { return active->faint; }
    glm::vec4 labelGlow() { return active->glow; }
    glm::vec4 particles() { return active->bubbles; }
    glm::vec4 updateText() { return active->update; }
    glm::vec4 accent() { return active->highlight; }

    void pickerBackground(uint8_t rgba[4]) {
        memcpy(rgba, active->background, 4);
    }

    void pickerPlaceholder(uint8_t rgba[4]) {
        memcpy(rgba, active->placeholder, 4);
    }
} // namespace Theme
