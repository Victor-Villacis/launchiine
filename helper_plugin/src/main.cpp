/**
 * launchiine helper
 *
 * launchiine opens the original Wii U Menu by renaming its own men.rpx for one start of the
 * menu (Aroma only replaces the menu while sd:/wiiu/environments/<env>/men.rpx exists).
 * It leaves sd:/wiiu/launchiine/restore-men.txt with two lines: the renamed file and the
 * original name. This plugin puts the file back as soon as any application starts - the
 * original menu has been loaded by then - so the next start of the menu is launchiine again.
 */
#include "RestoreMenu.h"
#include <cerrno>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <wups.h>

WUPS_PLUGIN_NAME("launchiine helper");
WUPS_PLUGIN_DESCRIPTION("Brings launchiine back after it opened the original Wii U Menu.");
WUPS_PLUGIN_VERSION("v1.1");
WUPS_PLUGIN_AUTHOR("vbarros22");
WUPS_PLUGIN_LICENSE("GPL");

WUPS_USE_WUT_DEVOPTAB();

namespace {
    constexpr const char *MARKER = "fs:/vol/external01/wiiu/launchiine/restore-men.txt";

    RestoreMenu::State inspect(const char *path) {
        struct stat st {};
        if (stat(path, &st) != 0) {
            return errno == ENOENT ? RestoreMenu::State::Missing : RestoreMenu::State::Unknown;
        }
        return S_ISREG(st.st_mode) && st.st_size > 0 ? RestoreMenu::State::Regular : RestoreMenu::State::Unknown;
    }

    void restoreLaunchiine() {
        FILE *f = fopen(MARKER, "rb");
        if (f == nullptr) {
            return;
        }
        char bytes[1024];
        const size_t length = fread(bytes, 1, sizeof(bytes), f);
        const bool complete = !ferror(f) && length > 0 && length < sizeof(bytes);
        if (fclose(f) == 0 && complete && RestoreMenu::restore(std::string(bytes, length), inspect, std::rename)) {
            remove(MARKER);
        }
    }
} // namespace

ON_APPLICATION_START() {
    restoreLaunchiine();
}
