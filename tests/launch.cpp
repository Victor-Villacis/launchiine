#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

struct MCPTitleListType {
    uint64_t titleId;
    char path[56];
    uint32_t appType = 0;
};
static bool wii;
static const char *device = "/vol/storage_usb01/title/";
static int handle         = 6, lookups, closed, checks, launches, status;
static uint64_t returned;
int MCP_Open() { return handle; }
int MCP_GetTitleInfo(int h, uint64_t, MCPTitleListType *out) {
    assert(h >= 0 && h == handle);
    ++lookups;
    out->titleId = returned;
    out->appType = wii ? 0x8000002E : 0;
    std::strncpy(out->path, device, sizeof(out->path));
    return status;
}
void MCP_Close(int h) {
    assert(h == handle && h >= 0);
    ++closed;
}
extern "C" int32_t ACPCheckTitleLaunchByTitleListTypeEx(MCPTitleListType *info, uint32_t) {
    ++checks;
    if (status == 99) {
        memset(info->path, 'a', sizeof(info->path));
        return 0;
    }
    strcpy(info->path, "prepared");
    return status;
}
// The platform boundary records the order of calls instead of launching.
#include <string>
static std::string calls;
static unsigned applet;
#define DEBUG_FUNCTION_LINE(...) ((void) 0)
extern "C" int32_t SYSSwitchToBrowser(void *) {
    calls += "browser";
    return 0;
}
extern "C" void SYSSwitchToEShop() {
    calls += "eshop";
}
extern "C" int32_t _SYSSwitchTo(uint32_t id) {
    applet = id;
    calls += "applet";
    return 0;
}
extern "C" int32_t _SYSLaunchTitleByPathFromLauncher(const char *path, uint32_t length) {
    assert(std::string(path, length) == "prepared");
    calls += "path";
    return 0;
}
constexpr int ACP_RESULT_BUSY                  = -1300;
constexpr int ACP_RESULT_USB_STORAGE_NOT_READY = -1301;
constexpr int ACP_RESULT_USB_MEDIA_NOT_READY   = -2105;
static int patchStatus;
int ACPAssignTitlePatch(MCPTitleListType *title) {
    assert(title->titleId == returned);
    calls += "assign ";
    return patchStatus;
}
void SYSLaunchTitle(uint64_t id) {
    assert(id == returned);
    calls += "game";
}
void _SYSLaunchTitleWithStdArgsInNoSplash(uint64_t id, void *) {
    assert(id == returned);
    calls += "wii";
}

#include <cstdlib>
#include <string_view>
using OSDynLoad_Module      = void *;
constexpr int OS_DYNLOAD_OK = 0;
static int drcStatus, screenStatus, screen, state, saved, reads;
static bool cmptReady, drcMissing;
static std::string xml;
static int useDrc(int) { return drcStatus; }
static int setScreen(int s) {
    screen = s;
    return screenStatus;
}
static int screenState() { return screen == 2 ? 0 : state; }
int OSDynLoad_Acquire(const char *, void **out) {
    *out = &screen;
    return 0;
}
int OSDynLoad_FindExport(void *, int, std::string_view name, void **out) {
    if (!cmptReady) return -1;
    if (name == "CMPTAcctSetScreenType") *out = (void *) setScreen;
    else if (name == "CMPTAcctSetDrcCtrlEnabled" && !drcMissing)
        *out = (void *) useDrc;
    else if (name == "CMPTCheckScreenState")
        *out = (void *) screenState;
    else
        return -1;
    return 0;
}
struct ACPMetaXml {
    uint64_t title_id;
    uint32_t drc_use, reserved_flag2, reserved_flag6;
};
static ACPMetaXml metadata{};
int ACPGetTitleMetaXml(uint64_t, ACPMetaXml *out) {
    *out = metadata;
    return metadata.title_id ? 0 : -1;
}
static void *memalign(size_t, size_t bytes) { return std::malloc(bytes); }
namespace FSUtils {
    int LoadFileToMem(std::string_view path, uint8_t **out, uint32_t *size) {
        if (path.find("wiidisplay.txt") != path.npos) return -1;
        assert(path == "fs:" + std::string(device, strnlen(device, sizeof(MCPTitleListType::path))) + "/meta/meta.xml");
        ++reads;
        if (xml.empty()) return -1;
        *out  = (uint8_t *) std::malloc(xml.size());
        *size = xml.size();
        std::memcpy(*out, xml.data(), *size);
        return *size;
    }
    void CreateSubfolder(const char *) {}
    void saveBufferToFile(const char *, void *, size_t) { ++saved; }
} // namespace FSUtils

#include "game/TitleLauncher.cpp"
#include "game/WiiDisplay.cpp"

static void testRoutes() {
    using TitleLauncher::Result;
    auto prepare = [] {
        assert(lookups == closed);
        calls += "prepare ";
    };
    const int before  = lookups;
    auto expectApplet = [&](uint64_t id, const char *expected, unsigned pfid = 0) {
        calls.clear();
        applet = 0;
        assert(*TitleLauncher::appletName(TitleLauncher::appletFor(id)));
        assert(TitleLauncher::launch(TitleLauncher::inspect(id, {}), prepare) == Result::ResumeMenu);
        assert(calls == expected && applet == pfid && lookups == before);
    };
    for (auto region : {0, 0x100, 0x200}) {
        expectApplet(0x0005001010040000ULL + region, "");
        expectApplet(0x000500301001200AULL + region, "browser");
        expectApplet(0x000500301001400AULL + region, "eshop");
        expectApplet(0x000500301001800AULL + region, "applet", 12);
        expectApplet(0x000500301001600AULL + region, "applet", 9);
        expectApplet(0x000500301001500AULL + region, "applet", 11);
        expectApplet(0x000500301001300AULL + region, "applet", 3);
    }

    calls.clear();
    constexpr auto id = 0x0005000010007000ULL;
    returned          = id + 1;
    assert(TitleLauncher::launch(TitleLauncher::inspect(id, {}), prepare) == Result::Unavailable && calls.empty());
    returned = id;
    using TitleLauncher::inspect;
    using TitleLauncher::launch;
    using TitleLauncher::Route;
    using WiiDisplay::Option;
    // Duplicate title IDs must not redirect a check onto a different
    // device while the reader for that device may still be active.
    MCPTitleListType prior{id, "/vol/storage_mlc01/title/"};
    assert(inspect(id, prior).route == Route::Missing && !reads);
    std::strcpy(prior.path, "/vol/storage_usb01/title/");
    device = "/vol/storage_mlc01/title/";
    assert(inspect(id, prior).route == Route::Missing && !reads);
    device = "/vol/storage_usb01/title/";
    const auto tv              = Option::TvOnly;
    const std::string injected = "<menu type=\"complex\"><reserved_flag2 type=\"hexBinary\"> 53583445 </reserved_flag2>"
                                 "<reserved_flag6>0x01</reserved_flag6></menu>";
    xml                        = "<menu><reserved_flag6>0</reserved_flag6></menu>";
    const auto normal          = inspect(id, {});
    xml                        = injected;
    assert(normal.route == Route::Installed && reads == 1);
    assert(launch(normal, prepare) == Result::HandoffRequested && calls == "assign prepare game" && reads == 1);
    calls.clear();
    const auto prompt = inspect(id, {});
    assert(prompt.route == Route::Wii && reads == 2);
    xml.clear();
    assert(launch(prompt, prepare) == Result::DisplayUnavailable && calls.empty());
    status = -1;
    assert(launch(prompt, prepare, tv) == Result::Unavailable && calls.empty());
    status = 0;
    device = "/vol/storage_mlc01/title/";
    assert(launch(prompt, prepare, tv) == Result::TitleChanged && calls.empty());
    device = "/vol/storage_usb01/title/";
    wii    = true;
    assert(launch(prompt, prepare, tv) == Result::TitleChanged && calls.empty());
    wii         = false;
    patchStatus = ACP_RESULT_USB_STORAGE_NOT_READY;
    assert(launch(prompt, prepare, tv) == Result::StorageNotReady && calls == "assign ");
    patchStatus = ACP_RESULT_USB_MEDIA_NOT_READY;
    assert(launch(prompt, prepare, tv) == Result::StorageNotReady);
    patchStatus = ACP_RESULT_BUSY;
    assert(launch(prompt, prepare, tv) == Result::Busy && saved == 0 && calls == "assign assign assign ");
    patchStatus = 0;
    calls.clear();
    assert(launch(prompt, prepare, tv) == Result::DisplayUnavailable && calls == "assign ");
    cmptReady  = true;
    drcMissing = true;
    assert(WiiDisplay::apply(tv) && !WiiDisplay::apply(Option::GamePadAsController));
    drcMissing = false;
    drcStatus  = -1;
    assert(launch(prompt, prepare, tv) == Result::DisplayUnavailable);
    drcStatus    = 0;
    screenStatus = -1;
    assert(launch(prompt, prepare, tv) == Result::DisplayUnavailable && saved == 0);
    screenStatus = 0;
    state        = -1;
    calls.clear();
    assert(launch(prompt, prepare, tv) == Result::HandoffRequested && calls == "assign prepare wii");
    assert(screen == 2 && reads == 2 && saved == 1);
    state = 0;
    calls.clear();
    assert(launch(inspect(id, {}), prepare) == Result::MetadataUnavailable && calls.empty());
    for (const auto *bad : {"<menu>", "<menuExtra></menu>", "<menu><reserved_flag2>xx</reserved_flag2></menu>", "<menu><reserved_flag2>1</menu>"}) {
        xml = bad;
        assert(inspect(id, {}).route == Route::UnknownMetadata);
    }
    xml = "<menu></menu>" + injected;
    assert(inspect(id, {}).route == Route::Installed);
    xml.clear();
    metadata = {id + 1, 1, 1, 1};
    assert(inspect(id, {}).route == Route::UnknownMetadata && !WiiDisplay::supportsGamePad(id));
    metadata.title_id = id;
    assert(inspect(id, {}).route == Route::Wii && WiiDisplay::supportsGamePad(id));
    assert(WiiDisplay::optionsFor(true).size() == 4 && WiiDisplay::optionsFor(false).size() == 3);
    metadata                = {};
    wii                     = true;
    const auto beforeNative = reads;
    assert(launch(inspect(id, {}), prepare, tv) == Result::HandoffRequested && calls == "assign prepare wii");
    assert(reads == beforeNative);
    calls.clear();
    wii    = false;
    device = "012345678901234567890123456789012345678901234567890123456789";
    xml    = "<menu></menu>";
    assert(inspect(id, {}).route == Route::Installed);
    xml.clear();
    returned = 0x000500301001230AULL; // outside the known browser regions
    assert(TitleLauncher::launch(TitleLauncher::inspect(returned, {}), prepare) == Result::HandoffRequested && calls == "assign prepare game");

    calls.clear();
    MCPTitleListType app{0x0005000F10007000ULL, "original"};
    status = -1;
    assert(TitleLauncher::launch(TitleLauncher::inspect(app.titleId, app), prepare) == Result::HomebrewUnavailable && calls.empty());
    status = 0;
    assert(TitleLauncher::launch(TitleLauncher::inspect(app.titleId, app), prepare) == Result::HandoffRequested && calls == "prepare path");
    assert(std::strcmp(app.path, "original") == 0);
}

// Each successful dispatch stops at a stubbed SYS boundary. The next cycle
// simulates a fresh selection, not the OS closing a running game.
static void testMixedRequests() {
    using namespace TitleLauncher;
    constexpr auto browser   = 0x000500301001210AULL;
    constexpr auto downloads = 0x000500301001810AULL;
    device                   = "/vol/storage_usb01/title/";
    xml                      = "<menu></menu>";
    cmptReady                = true;
    const auto initialSaves  = saved;
    int prepared             = 0;
    auto prepare             = [&] {
        assert(lookups == closed && calls == "assign ");
        ++prepared;
        calls += "prepare ";
    };
    auto request = [&](uint64_t id, Result expected, const char *sequence) {
        calls.clear();
        const auto before = prepared;
        const auto plan   = inspect(id, {});
        std::optional<WiiDisplay::Option> display;
        if (plan.route == Route::Wii) display = WiiDisplay::Option::TvOnly;
        const auto result = launch(plan, prepare, display);
        assert(result == expected && calls == sequence && lookups == closed);
        assert(prepared == before + (result == Result::HandoffRequested));
        const bool failure = result != Result::HandoffRequested && result != Result::ResumeMenu;
        assert(bool(*failureReason(result)) == failure);
    };

    for (int i = 0; i < 128; ++i) {
        const auto id = 0x0005000010007000ULL + i;
        wii           = i % 2;
        // A response left over from the previous selection, then a lookup
        // error returning a plausible record. Neither may reach ACP.
        returned = id - 1;
        request(id, Result::Unavailable, "");
        returned = id;
        status   = -1;
        request(id, Result::Unavailable, "");
        status = 0;
        for (const auto readiness : {ACP_RESULT_USB_STORAGE_NOT_READY, ACP_RESULT_USB_MEDIA_NOT_READY, ACP_RESULT_BUSY}) {
            patchStatus = readiness;
            request(id, readiness == ACP_RESULT_BUSY ? Result::Busy : Result::StorageNotReady, "assign ");
        }
        // Applets can still return to the same menu while the drive is busy.
        const auto before = lookups;
        request(browser, Result::ResumeMenu, "browser");
        request(downloads, Result::ResumeMenu, "applet");
        assert(applet == 12 && lookups == before && prepared == i && saved == initialSaves + i / 2);
        patchStatus = 0;
        request(id, Result::HandoffRequested, wii ? "assign prepare wii" : "assign prepare game");
    }
    assert(prepared == 128 && saved == initialSaves + 64);
}

#include "game/UsbStatus.h"
#include "menu/UsbLaunchWait.h"

static void checkUsbLaunchWait() {
    using Result = UsbLaunchWait::Result;
    struct Reader {
        UsbStatus status;
        bool paused = false, parked = false;
        int snapshots = 0;
        void setPaused(bool value) { paused = value; }
        bool pauseForLaunch() { paused = true; return parked; }
        UsbStatus usbStatus() { assert(paused && parked); ++snapshots; return status; }
    } reader;
    reader.status.latestGames = 174;
    UsbLaunchWait wait;
    int calls = 0;
    auto start = [&](Result expected) {
        assert(wait.begin(2500, [&, expected](Result result) {
            assert(result == expected && !wait.pending());
            assert(reader.paused == (expected == Result::Ready));
            ++calls;
        }));
        assert(!wait.begin(3000, [](Result) { assert(false); }));
    };
    start(Result::Cancelled);
    wait.poll(reader, 20);
    assert(reader.paused && !calls && !reader.snapshots);
    wait.cancel(reader);
    wait.cancel(reader);
    wait.poll(reader, 40);
    assert(calls == 1 && !reader.paused);

    start(Result::Busy);
    wait.poll(reader, 2499);
    reader.parked = true;
    wait.poll(reader, 2500);
    wait.poll(reader, 2501);
    assert(calls == 2 && !reader.paused && !reader.snapshots);
    for (int i = 0; i < 3; ++i) {
        reader.status.latestGames = i == 0 ? 0 : 174;
        reader.status.mediaError = i == 1;
        reader.status.error = i == 2 ? UsbStatus::Error::List : UsbStatus::Error::None;
        start(Result::Unavailable);
        wait.poll(reader, 0);
        assert(!reader.paused && !wait.pending());
    }
    reader.status.error = UsbStatus::Error::None;
    reader.parked = false;
    start(Result::Ready);
    wait.poll(reader, 0);
    assert(calls == 5 && wait.pending());
    reader.parked = true;
    wait.poll(reader, 15);
    wait.poll(reader, 30);
    assert(reader.paused && calls == 6 && reader.snapshots == 4);
    reader.setPaused(false);
    // A Wii display choice rechecks storage, even after successful inspection.
    reader.status.mediaError = true;
    start(Result::Unavailable);
    wait.poll(reader, 0);
    assert(!reader.paused && calls == 7);
    puts("USB launch wait PASS for cancellation, late completion, removal, error, retry and display confirmation");
}

int main() {
    checkUsbLaunchWait();
    constexpr uint64_t game = 0x0005000010007000ULL;
    auto start              = [&](const MCPTitleListType &t) {
        assert(t.titleId == game && closed == lookups);
        ++launches;
    };
    handle = -7;
    assert(!LaunchCheck::installed(game, start) && !lookups && !closed);
    handle = 4;
    assert(!LaunchCheck::installed(game, start)); // wrong title
    returned = game;
    status   = -1;
    assert(!LaunchCheck::installed(game, start) && launches == 0 && closed == 2);
    status = 0;
    assert(LaunchCheck::installed(game, start) && launches == 1 && closed == 3);

    constexpr uint64_t app = 0x0005000F10007000ULL;
    MCPTitleListType rec{app, {}};
    auto run = [](const char *path, uint32_t size) {
        assert(std::strcmp(path, "prepared") == 0 && size == 8);
        ++launches;
    };
    assert(!LaunchCheck::homebrew(app, rec, run));
    memset(rec.path, 'x', sizeof(rec.path));
    assert(!LaunchCheck::homebrew(app, rec, run));
    strcpy(rec.path, "original");
    assert(!LaunchCheck::homebrew(app + 1, rec, run) && checks == 0);
    status = -1;
    assert(!LaunchCheck::homebrew(app, rec, run));
    status = 99;
    assert(!LaunchCheck::homebrew(app, rec, run) && launches == 1);
    status = 0;
    assert(LaunchCheck::homebrew(app, rec, run) && launches == 2 && checks == 3);
    assert(strcmp(rec.path, "original") == 0);
    testRoutes();
    testMixedRequests();
    puts("PASS launch preflight, regional applets, homebrew, 128 mixed native/Wii handoffs with storage failures and retry");
}
