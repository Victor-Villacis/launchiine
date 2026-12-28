// Run the real theme reader and selector with an in-memory, non-overwriting
// FAT volume and a set of embedded filenames. No GUI or GPU is needed.
#include "resources/Resources.h"
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

namespace glm {
    struct vec4 {
        float r, g, b, a;
        vec4(float r, float g, float b, float a) : r(r), g(g), b(b), a(a) {}
    };
} // namespace glm

namespace {
    enum class Fault { None,
                       Directory,
                       Read,
                       Write,
                       Verify,
                       Corrupt,
                       RemoveOld,
                       Stage,
                       Commit,
                       Rollback };
    Fault fault = Fault::None;
    std::map<std::string, std::string> files;
    std::set<std::string> resources;
    const std::string path     = "fs:/vol/external01/wiiu/launchiine/theme.txt";
    const std::string stage    = "fs:/vol/external01/wiiu/launchiine/theme.tmp";
    const std::string font = "fs:/vol/external01/wiiu/launchiine/typeface.txt";
    const std::string fontStage = "fs:/vol/external01/wiiu/launchiine/typeface.tmp";
    const std::string fontPrevious = "fs:/vol/external01/wiiu/launchiine/typeface.prev";
    const std::string previous = "fs:/vol/external01/wiiu/launchiine/theme.prev";
} // namespace

bool Resources::HasFile(const char *name) {
    return resources.count(name) != 0;
}

namespace FSUtils {
    bool CreateSubfolder(const char *) {
        return fault != Fault::Directory;
    }
    int LoadFileToMem(const char *name, uint8_t **bytes, uint32_t *size, uint32_t limit) {
        assert(limit == 128);
        if (fault == Fault::Read || (fault == Fault::Verify && name == stage)) {
            errno = EIO;
            return -1;
        }
        auto item = files.find(name);
        if (item == files.end()) {
            errno = ENOENT;
            return -1;
        }
        if (item->second.empty() || item->second.size() > limit) {
            return -2;
        }
        *size  = item->second.size();
        *bytes = static_cast<uint8_t *>(std::malloc(*size));
        std::memcpy(*bytes, item->second.data(), *size);
        return *size;
    }
    int saveBufferToFile(const char *name, void *bytes, size_t size) {
        assert((name == stage || name == fontStage) && size > 0);
        if (fault == Fault::Write) --size;
        files[name].assign(static_cast<const char *>(bytes), size);
        if (fault == Fault::Corrupt) files[name].back() = ' ';
        return size;
    }
} // namespace FSUtils

namespace Theme {
    int remove(const char *name) {
        if (fault == Fault::RemoveOld && name == previous) {
            errno = EIO;
            return -1;
        }
        if (files.erase(name)) return 0;
        errno = ENOENT;
        return -1;
    }
    int rename(const char *from, const char *to) {
        if ((fault == Fault::Stage && from == path) ||
            (fault == Fault::Commit && from == stage) ||
            (fault == Fault::Rollback && to == path)) {
            return -1;
        }
        if (!files.count(from) || files.count(to)) return -1;
        files[to] = files.at(from);
        files.erase(from);
        return 0;
    }
} // namespace Theme

#define DEBUG_FUNCTION_LINE(...) ((void) 0)
#include "game/Theme.cpp"

namespace {
    using Theme::Id;

    void checkTheme(Id id) {
        Theme::load();
        assert(Theme::current() == id);
        assert(Theme::isDark() == (id != Id::Light));
        assert(Theme::illustrated() == (id == Id::Midnight || id == Id::Retro90s));
    }

    void parsing() {
        checkTheme(Id::Light);
        files[path] = "dark";
        checkTheme(Id::Dark);
        files[path] = " \tretro90s\r\n";
        checkTheme(Id::Retro90s);
        files[path] = "midnight\r\n";
        checkTheme(Id::Midnight);
        for (auto invalid : {"", " ", "darkened", "light\ndark", "retro", "../dark"}) {
            files[path] = invalid;
            checkTheme(Id::Light);
        }
        files[path] = std::string("dark\0other", 10);
        checkTheme(Id::Light);
        assert(files.size() == 1);
    }

    void persistence() {
        files.clear();
        struct Case {
            Id id;
            const char *key, *label;
        };
        for (const auto &choice : {Case{Id::Dark, "dark", "Dark"}, Case{Id::Midnight, "midnight", "Midnight"},
                                   Case{Id::Retro90s, "retro90s", "Retro 90s"}, Case{Id::Light, "light", "Light"}}) {
            const auto before = Theme::current();
            assert(Theme::save(choice.id));
            assert(Theme::current() == before);
            assert(files.size() == 1 && files.at(path) == std::string(choice.key) + "\n");
            checkTheme(choice.id);
            assert(Theme::name(Theme::current()) == std::string(choice.label));
        }
        assert(!Theme::save(static_cast<Id>(999)));
        assert(files.at(path) == "light\n");
    }

    void interruptedSwap() {
        files[path] = "dark\n";
        checkTheme(Id::Dark);
        for (auto fail : {Fault::Directory, Fault::Read, Fault::Write, Fault::Verify, Fault::Corrupt,
                          Fault::RemoveOld, Fault::Stage, Fault::Commit, Fault::Rollback}) {
            fault = fail;
            assert(!Theme::save(Id::Retro90s));
            assert(Theme::current() == Id::Dark);
            assert(files.at(fail == Fault::Rollback ? previous : path) == "dark\n");
            fault = Fault::None;
            checkTheme(Id::Dark);
        }
        // Lost power after moving the old file aside. Never trust a staged file.
        assert(!files.count(path));
        files[stage] = "midnight\n";
        checkTheme(Id::Dark);
        assert(Theme::save(Id::Retro90s));
        assert(files.size() == 1 && files.at(path) == "retro90s\n");
        // Lost power after committing but before removing the previous file.
        files[previous] = "dark\n";
        checkTheme(Id::Retro90s);
    }

    void typefaces() {
        using Theme::Typeface;
        files.clear();
        files[path] = "midnight\n";
        checkTheme(Id::Midnight);
        assert(Theme::typeface() == Typeface::Automatic);
        for (auto face : {Typeface::Classic, Typeface::Atkinson, Typeface::Automatic}) {
            auto before = Theme::typeface();
            assert(Theme::saveTypeface(face) && Theme::typeface() == before);
            checkTheme(Id::Midnight);
            assert(Theme::typeface() == face && files.size() == 2);
        }
        assert(!Theme::saveTypeface(static_cast<Typeface>(0xfe)));
        files.erase(font);
        files[fontPrevious] = "atkinson\r\n";
        files[fontStage] = "automatic\n";
        checkTheme(Id::Midnight);
        assert(Theme::typeface() == Typeface::Atkinson);
        assert(Theme::saveTypeface(Typeface::Classic));
        assert(files.size() == 2 && files.at(font) == "classic\n");
        fault = Fault::Corrupt;
        assert(!Theme::saveTypeface(Typeface::Atkinson));
        fault = Fault::None;
        checkTheme(Id::Midnight);
        assert(Theme::typeface() == Typeface::Classic);
        files[font] = std::string(1024, 'a');
        checkTheme(Id::Midnight);
        assert(Theme::typeface() == Typeface::Automatic && !Theme::saveTypeface(Typeface::Atkinson));
        files.clear();
    }

    void artwork() {
        resources   = {"dark_tile.png", "midnight_tile.png", "retro90s_tile.png", "dark_dot.png",
                     "dark_infoBackground.png", "midnight_infoBackground.png"};
        files[path] = "light";
        checkTheme(Id::Light);
        assert(Theme::resourceName(nullptr).empty() && Theme::resourceName("").empty());
        assert(Theme::resourceName("tile.png") == "tile.png");
        assert(std::strcmp(Theme::infoBackground(), "background.png") == 0);
        files[path] = "dark";
        checkTheme(Id::Dark);
        assert(Theme::resourceName("tile.png") == "dark_tile.png");
        assert(Theme::resourceName(Theme::infoBackground()) == "dark_infoBackground.png");
        files[path] = "midnight";
        checkTheme(Id::Midnight);
        assert(Theme::resourceName("tile.png") == "midnight_tile.png");
        assert(Theme::resourceName("dot.png") == "dark_dot.png");
        assert(Theme::resourceName("unmodified.png") == "unmodified.png");
        assert(Theme::resourceName(Theme::infoBackground()) == "midnight_infoBackground.png");
        assert(Theme::save(Id::Retro90s));
        assert(Theme::resourceName("tile.png") == "midnight_tile.png");
        checkTheme(Id::Retro90s);
        assert(Theme::resourceName("tile.png") == "retro90s_tile.png");
        assert(Theme::resourceName("dot.png") == "dark_dot.png");
        assert(std::strcmp(Theme::infoBackground(), "background.png") == 0);
        resources.insert("retro90s_infoBackground.png");
        assert(Theme::resourceName(Theme::infoBackground()) == "retro90s_infoBackground.png");
    }

    void palettes() {
        const auto picker = [](int r, int g, int b) {
            uint8_t bg[4], tile[4];
            Theme::pickerBackground(bg);
            Theme::pickerPlaceholder(tile);
            assert(bg[0] == r && bg[1] == g && bg[2] == b && bg[3] == 250);
            assert(tile[3] == 255 && std::memcmp(bg, tile, 3) != 0);
        };
        files[path] = "light";
        checkTheme(Id::Light);
        picker(240, 243, 246);
        assert(Theme::textStrong().r == 0.22f && Theme::accent().g == 0.85f);
        files[path] = "dark";
        checkTheme(Id::Dark);
        picker(22, 24, 27);
        assert(Theme::textStrong().r == 0.92f && Theme::updateText().g == 0.45f);
        files[path] = "midnight";
        checkTheme(Id::Midnight);
        picker(9, 21, 43);
        assert(Theme::accent().r == 86 / 255.0f && Theme::accent().g == 231 / 255.0f && Theme::accent().b == 1.0f);
        assert(Theme::textMuted().b > Theme::textMuted().r);
        files[path] = "retro90s";
        checkTheme(Id::Retro90s);
        picker(33, 20, 55);
        assert(Theme::accent().r == 1.0f && Theme::accent().g == 219 / 255.0f && Theme::accent().b == 89 / 255.0f);
        assert(Theme::text().r > Theme::text().b);
    }
} // namespace

int main() {
    parsing();
    persistence();
    interruptedSwap();
    typefaces();
    artwork();
    palettes();
    std::puts("Theme PASS (four palettes, three typefaces, resource fallback, restart, write failures and interrupted swaps)");
}
