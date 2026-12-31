#include "TitleLauncher.h"
#include "LaunchCheck.h"
#include "TitleId.h"
#include "utils/logger.h"
#include <coreinit/title.h>
#include <cstring>
#include <nn/acp/title.h>
#include <sysapp/launch.h>
#include <sysapp/switch.h>

extern "C" int32_t SYSSwitchToBrowser(void *);
extern "C" int32_t _SYSLaunchTitleByPathFromLauncher(const char *path, uint32_t pathLength);
extern "C" int32_t _SYSSwitchTo(uint32_t pfid);

namespace TitleLauncher {
    namespace {
        struct Shortcut {
            uint64_t japanId;
            Applet applet;
            const char *label;
        };

        constexpr Shortcut shortcuts[] = {
                {0x0005001010040000ULL, Applet::Menu, "Wii U Menu"},
                {0x000500301001200AULL, Applet::Browser, "Internet Browser"},
                {0x000500301001400AULL, Applet::EShop, "Nintendo eShop"},
                {0x000500301001800AULL, Applet::Downloads, "Download Management"},
                {0x000500301001600AULL, Applet::Miiverse, "Miiverse"},
                {0x000500301001500AULL, Applet::Friends, "Friend List"},
                {0x000500301001300AULL, Applet::TVii, "Nintendo TVii"},
        };

        void switchTo(Applet applet) {
            switch (applet) {
                case Applet::Browser:
                    SYSSwitchToBrowser(nullptr);
                    break;
                case Applet::EShop:
                    SYSSwitchToEShop();
                    break;
                case Applet::Downloads:
                    _SYSSwitchTo(12);
                    break;
                case Applet::Miiverse:
                    _SYSSwitchTo(9);
                    break;
                case Applet::Friends:
                    _SYSSwitchTo(11);
                    break;
                case Applet::TVii:
                    _SYSSwitchTo(3);
                    break;
                case Applet::Menu:
                case Applet::None:
                    break;
            }
        }
    } // namespace

    Applet appletFor(uint64_t id) {
        for (const auto &entry : shortcuts) {
            if (id == entry.japanId || id == entry.japanId + 0x100 || id == entry.japanId + 0x200) {
                return entry.applet;
            }
        }
        return Applet::None;
    }

    const char *appletName(Applet applet) {
        for (const auto &entry : shortcuts) {
            if (applet == entry.applet) {
                return entry.label;
            }
        }
        return "";
    }

    Plan inspect(uint64_t id, const MCPTitleListType &cached) {
        if (appletFor(id) != Applet::None) {
            return {id, cached, Route::Applet};
        }
        if (isHomebrewTitle(id)) {
            return {id, cached, Route::Homebrew};
        }
        Plan plan{id, {}, Route::Missing};
        LaunchCheck::installed(id, [&](const MCPTitleListType &title) {
            // The grid retains the first device for duplicate IDs. Do not
            // follow a changed live record onto USB without a reader pause.
            if (isCatalogTitleId(id) && cached.path[0]) {
                constexpr char usb[] = "/vol/storage_usb";
                const bool fromUsb   = std::strncmp(cached.path, usb, sizeof(usb) - 1) == 0;
                const bool nowUsb    = std::strncmp(title.path, usb, sizeof(usb) - 1) == 0;
                if (fromUsb != nowUsb) return;
            }
            plan.record = title;
            plan.route  = Route::Installed;
            if (!isCatalogTitleId(id)) {
                return;
            }
            char path[sizeof(title.path) + 1] = {};
            std::memcpy(path, title.path, sizeof(title.path));
            auto kind = WiiDisplay::classify(id, (uint32_t) title.appType, path);
            if (kind == WiiDisplay::Kind::Wii) {
                plan.route = Route::Wii;
            } else if (kind == WiiDisplay::Kind::Unknown) {
                plan.route = Route::UnknownMetadata;
            }
        });
        return plan;
    }

    const char *failureReason(Result result) {
        switch (result) {
            case Result::TitleChanged:
                return "Title changed during launch";
            case Result::MetadataUnavailable:
                return "Cannot read game metadata";
            case Result::DisplayUnavailable:
                return "Wii display setting failed";
            case Result::HomebrewUnavailable:
                return "Check the app files on SD";
            case Result::Busy:
                return "System busy. Try again.";
            case Result::StorageNotReady:
                return "USB storage is still starting";
            case Result::Unavailable:
                return "Title unavailable on storage";
            default:
                return "";
        }
    }

    Result launch(const Plan &plan, const std::function<void()> &prepare, std::optional<WiiDisplay::Option> display) {
        const auto id = plan.id;
        auto title    = plan.record;
        switch (plan.route) {
            case Route::Missing:
                return Result::Unavailable;
            case Route::UnknownMetadata:
                return Result::MetadataUnavailable;
            case Route::Applet:
                switchTo(appletFor(id));
                return Result::ResumeMenu;
            case Route::Homebrew: {
                bool sent = LaunchCheck::homebrew(id, title, [&](const char *path, uint32_t length) {
                    prepare();
                    _SYSLaunchTitleByPathFromLauncher(path, length);
                });
                return sent ? Result::HandoffRequested : Result::HomebrewUnavailable;
            }
            case Route::Wii:
                // The user may have spent minutes in the prompt. Recheck identity
                // without classifying the title a second time.
                if (!LaunchCheck::installed(id, [&](const MCPTitleListType &fresh) { title = fresh; })) {
                    return Result::Unavailable;
                }
                if (title.appType != plan.record.appType || std::strncmp(title.path, plan.record.path, sizeof(title.path)) != 0) {
                    return Result::TitleChanged;
                }
                if (!display) {
                    return Result::DisplayUnavailable;
                }
                break;
            case Route::Installed:
                break;
        }

        // Some titles have no separate patch. Only stop on an explicit unready
        // device or busy service, before shutting down the loader or audio.
        const auto patch = ACPAssignTitlePatch(&title);
        if (patch == ACP_RESULT_BUSY) {
            return Result::Busy;
        }
        if (patch == ACP_RESULT_USB_STORAGE_NOT_READY || patch == ACP_RESULT_USB_MEDIA_NOT_READY) {
            return Result::StorageNotReady;
        }
        if (plan.route == Route::Wii) {
            if (!WiiDisplay::apply(*display)) {
                return Result::DisplayUnavailable;
            }
            WiiDisplay::saveChoice(id, *display);
        }
        DEBUG_FUNCTION_LINE("Launch %016llX route %d, patch status %d", id, (int) plan.route, (int) patch);
        prepare();
        if (plan.route == Route::Wii) {
            _SYSLaunchTitleWithStdArgsInNoSplash(id, nullptr);
        } else {
            SYSLaunchTitle(id);
        }
        return Result::HandoffRequested;
    }
} // namespace TitleLauncher
