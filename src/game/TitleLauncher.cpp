#include "TitleLauncher.h"
#include "LaunchCheck.h"
#include "TitleId.h"
#include "WiiDisplay.h"
#include "utils/logger.h"
#include <coreinit/title.h>
#include <cstring>
#include <nn/acp/title.h>
#include <sysapp/launch.h>

extern "C" int32_t SYSSwitchToBrowser(void *);
extern "C" int32_t _SYSLaunchTitleByPathFromLauncher(const char *path, uint32_t pathLength);
extern "C" int32_t SYSSwitchToEShop(void *);
extern "C" int32_t _SYSSwitchTo(uint32_t pfid);

namespace {
    // Exact regional IDs only. Other system titles (including Settings)
    // follow the ordinary installed-title path.
    bool handleApplet(uint64_t id) {
        switch (id) {
            case 0x0005001010040000ULL:
            case 0x0005001010040100ULL:
            case 0x0005001010040200ULL:
                DEBUG_FUNCTION_LINE("Skip launching the Wii U Menu");
                return true;
            case 0x000500301001200AULL:
            case 0x000500301001210AULL:
            case 0x000500301001220AULL:
                SYSSwitchToBrowser(nullptr);
                return true;
            case 0x000500301001400AULL:
            case 0x000500301001410AULL:
            case 0x000500301001420AULL:
                SYSSwitchToEShop(nullptr);
                return true;
            case 0x000500301001800AULL:
            case 0x000500301001810AULL:
            case 0x000500301001820AULL:
                _SYSSwitchTo(12); // Download Management
                return true;
            case 0x000500301001600AULL:
            case 0x000500301001610AULL:
            case 0x000500301001620AULL:
                _SYSSwitchTo(9); // Miiverse
                return true;
            case 0x000500301001500AULL:
            case 0x000500301001510AULL:
            case 0x000500301001520AULL:
                _SYSSwitchTo(11); // Friends
                return true;
            case 0x000500301001300AULL:
            case 0x000500301001310AULL:
            case 0x000500301001320AULL:
                _SYSSwitchTo(3); // TVii
                return true;
            default:
                return false;
        }
    }
} // namespace

bool TitleLauncher::isWii(const MCPTitleListType &record) {
    char path[sizeof(record.path) + 1] = {};
    std::memcpy(path, record.path, sizeof(record.path));
    return WiiDisplay::isWiiTitle(record.titleId, (uint32_t) record.appType, path);
}

TitleLauncher::Result TitleLauncher::launch(uint64_t id, const MCPTitleListType &record, const std::function<void()> &prepare) {
    if (handleApplet(id)) {
        return Result::ResumeMenu;
    }
    if (isHomebrewTitle(id)) {
        // Aroma prepares the path in a copy of the original homebrew record.
        bool sent = LaunchCheck::homebrew(id, record, [&](const char *path, uint32_t length) {
            prepare();
            _SYSLaunchTitleByPathFromLauncher(path, length);
        });
        return sent ? Result::HandoffRequested : Result::Unavailable;
    }

    bool sent = LaunchCheck::installed(id, [&](MCPTitleListType &title) {
        prepare();
        ACPAssignTitlePatch(&title);
        DEBUG_FUNCTION_LINE("Launching %016llX", id);
        if (isWii(title)) {
            _SYSLaunchTitleWithStdArgsInNoSplash(id, nullptr);
        } else {
            SYSLaunchTitle(id);
        }
    });
    return sent ? Result::HandoffRequested : Result::Unavailable;
}
