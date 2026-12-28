// Regression for the 300-icon boundary and metadata changing while a Wii
// display prompt is open. This links the production modules directly.
#include "game/GameList.h"
#include "game/TitleLauncher.h"
#include "gui/GamePicker.h"
#include "gui/PickerIndex.h"

namespace {
    using TitleLauncher::Result;
    using TitleLauncher::Route;
    using WiiDisplay::Option;

    constexpr auto wiiXml    = R"(<menu><reserved_flag2 type="hexBinary">53583445</reserved_flag2><reserved_flag6>1</reserved_flag6></menu>)";
    constexpr auto nativeXml = "<menu><reserved_flag2>0</reserved_flag2><reserved_flag6>0</reserved_flag6></menu>";

    void prepare() {
        assert(sim::opens == 0);
        boundary::calls += "prepare ";
    }

    const gameInfo &selectLast(GameList &games, int total) {
        using namespace GamePicker;
        sim::ms = sim::counts = 0;
        sim::files.clear();
        sim::scanLog.clear();
        sim::active = [total] { return sim::ms < 4000 ? Scenario{7, 7, 0} : Scenario{total, total, 0}; };
        assert(games.load() == total);
        sim::active = {};
        for (int i = 0; i < total; ++i) games.pollEvents();
        assert(games.readyTitleCount() == (size_t) total);
        assert(games.usbStatus().latestGames == (size_t) total - 7);

        Index index;
        std::vector<Index::Entry> entries;
        for (auto *item : games.snapshot()) {
            entries.push_back({item->titleId, 0, false, item->name});
        }
        index.rebuild(std::move(entries));
        Layout view;
        assert(view.replace(index.browse(0)));
        const int last = total - 1;
        auto selected  = view.choose(0);
        for (int i = 0; i < last / PER_PAGE; ++i) selected = view.move(selected, Move::NextPage);
        for (int i = 0; i < (last % PER_PAGE) / COLS; ++i) selected = view.move(selected, Move::Down);
        for (int i = 0; i < last % COLS; ++i) selected = view.move(selected, Move::Right);
        assert(selected == sim::gameId(last) && view.offset(selected) == last);
        assert(view.onPage(selected, last / PER_PAGE) && !view.move(selected, Move::NextPage));
        auto *item = games.getGameInfo(selected);
        assert(item && isUsbTitle(*item));
        return *item;
    }

    void checkLaunches(const gameInfo &item) {
        using namespace boundary;
        const auto id   = item.titleId;
        const auto path = "fs:" + item.gamePath + "/meta/meta.xml";
        auto metadata   = [&](const std::string &xml) {
            if (xml.empty()) sim::files.erase(path);
            else
                sim::files[path] = Bytes(xml.begin(), xml.end());
        };
        auto inspect = [&](MCPAppType type) {
            current.appType = type;
            return TitleLauncher::inspect(id, item.mcpInfo);
        };
        auto dispatch = [&](const TitleLauncher::Plan &plan, std::optional<Option> option = {}) {
            const auto reads = sim::acps;
            assert(TitleLauncher::launch(plan, prepare, option) == Result::HandoffRequested);
            assert(dispatched == id && !sim::opens && sim::acps == reads);
            if (option) {
                assert(calls == "patch controller screen check prepare wii");
                Option saved;
                assert(WiiDisplay::lastChoice(id, saved) && saved == *option);
                const auto writes = sim::writes.size();
                WiiDisplay::saveChoice(id, saved);
                assert(sim::writes.size() == writes);
            } else {
                assert(calls == "patch prepare native" && sim::writes.empty());
            }
        };

        // A later change on disk must not silently switch the chosen route.
        reset(item.mcpInfo);
        metadata(nativeXml);
        const auto native = inspect(MCP_APP_TYPE_GAME);
        assert(native.route == Route::Installed);
        metadata(wiiXml);
        dispatch(native);

        reset(item.mcpInfo);
        const auto injected = inspect(MCP_APP_TYPE_GAME);
        assert(injected.route == Route::Wii);
        metadata("");
        dispatch(injected, Option::TvOnly);
        assert(screen == 1 && controller == 0);

        // An explicit Wii type is sufficient even without readable metadata.
        reset(item.mcpInfo);
        sim::filesAvailableAt = sim::ms + 1000;
        const auto wii        = inspect(MCP_APP_TYPE_GAME_WII);
        assert(wii.route == Route::Wii);
        dispatch(wii, Option::GamePadOnly);
        assert(screen == 2 && controller == 0);

        // Unreadable ordinary titles need a new plan before retrying.
        reset(item.mcpInfo);
        sim::filesAvailableAt = sim::ms + 1000;
        const auto unknown    = inspect(MCP_APP_TYPE_GAME);
        assert(unknown.route == Route::UnknownMetadata);
        metadata(wiiXml);
        assert(TitleLauncher::launch(unknown, prepare) == Result::MetadataUnavailable);
        assert(!dispatched && calls.empty() && sim::writes.empty());
        dispatch(inspect(MCP_APP_TYPE_GAME), Option::TvAndGamePad);
        assert(screen == 3 && controller == 0);

        // A partial XML record can use ACP only for the same title ID.
        reset(item.mcpInfo);
        metadata("<menu><reserved_flag2>1</reserved_flag2>");
        sim::customizeMetadata = [](ACPMetaXml &meta) { ++meta.title_id; };
        assert(inspect(MCP_APP_TYPE_GAME).route == Route::UnknownMetadata);
        sim::customizeMetadata = [](ACPMetaXml &meta) {
            meta.reserved_flag2 = meta.reserved_flag6 = meta.drc_use = 1;
        };
        const auto fallback = inspect(MCP_APP_TYPE_GAME);
        assert(fallback.route == Route::Wii && WiiDisplay::supportsGamePad(id));
        dispatch(fallback, Option::GamePadAsController);
        assert(screen == 3 && controller == 1);

        // A disappearing USB game or a replacement at another path must
        // not apply display settings or shut down the loader.
        reset(item.mcpInfo);
        metadata(wiiXml);
        const auto pending = inspect(MCP_APP_TYPE_GAME);
        current.titleId    = sim::gameId(0);
        assert(TitleLauncher::launch(pending, prepare, Option::TvOnly) == Result::Unavailable);
        current.titleId = id;
        std::strcpy(current.path, "/vol/storage_mlc01/changed");
        assert(TitleLauncher::launch(pending, prepare, Option::TvOnly) == Result::TitleChanged);
        assert(!dispatched && !sim::opens && calls.empty() && sim::writes.empty());
    }
} // namespace

int main() {
    for (int total : {299, 300, 301, 317}) {
        GameList games;
        checkLaunches(selectLast(games, total));
        std::cout << total << " titles PASS, last USB selection, native/Wii launch plans and safe retry\n";
    }
    assert(GuiImageData::live == 0);
}
