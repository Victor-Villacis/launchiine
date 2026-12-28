// Run the production version-list service against memory-only HTTP and files.
#include "catalog_platform.h"
#include <iostream>

struct MCPTitleListType {
    uint64_t titleId;
    uint16_t titleVersion;
};
struct MCPSysProdSettings {
    int product_area;
};
enum { MCP_REGION_JAPAN  = 1,
       MCP_REGION_EUROPE = 4 };
using MCPError = int;
int MCP_Open() { return 1; }
int MCP_GetSysProdSettings(int, MCPSysProdSettings *settings) {
    settings->product_area = MCP_REGION_EUROPE;
    return 0;
}
void MCP_Close(int) {}
void ACFinalize() {}
using NSSLContextHandle = int;
using NSSLServerCertId  = int;
enum { NSSL_SERVER_CERT_GROUP_NINTENDO_FIRST = 1,
       NSSL_SERVER_CERT_GROUP_NINTENDO_LAST  = 2 };
void NSSLInit() {}
void NSSLFinish() {}
int NSSLCreateContext(int) { return 3; }
void NSSLAddServerPKI(int, int) {}
void NSSLDestroyContext(int) {}

#include "game/Updates.cpp"

namespace {
    using Status                   = Updates::Status;
    constexpr uint64_t GAME        = 0x0005000000000001ULL;
    constexpr uint64_t PATCH       = 0x0005000E00000001ULL;
    const MCPTitleListType games[] = {{GAME, 0}, {PATCH, 4}, {GAME + 1, 0}};
    const std::string lookup       = std::string(TAGAYA_URL) + "/EUR/NN/latest_version";
    const std::string list         = "https://example.test/tagaya/versionlist/EUR/NN/list/123.versionlist";
    const std::string endpoint     = "<version>123</version><fqdn>example.test</fqdn>";
    const std::string row          = "<title><id>0005000E00000001</id><version>16</version></title>";

    template<class Predicate>
    void waitUntil(Predicate ready) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!ready()) {
            assert(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    Updates::Snapshot settled(Status expected) {
        waitUntil([] { return Updates::snapshot().status != Status::Checking; });
        auto result = Updates::snapshot();
        assert(result.status == expected);
        return result;
    }

    void checkLimits() {
        auto cache = UpdateList::parseCache("checked 100\r\n00000001 1\r\n");
        assert(cache.fresh(100) && !cache.fresh(99) && !cache.fresh(100 + 6 * 60 * 60));
        assert(UpdateList::parseCache("00000001 65536\n").latest.empty());
        assert(UpdateList::parseCache("00000001 7garbage\n").latest.empty());
        assert(UpdateList::parseCache("00000001 15\n0000000").latest.empty());
        assert(UpdateList::parse("<list>" + row).empty());
        assert(UpdateList::parse("<list>" + row + "<title></list>").empty());
        assert(UpdateList::parse("<list><title><id>0005000E00000002</id></title>" + row + "</list>").empty());
        assert(UpdateList::parse("<list>" + row + "<title><id>0005000E00000002</id><version>65536</version></title></list>").empty());
        std::string body(UpdateList::MAX_BYTES - 1, 'x');
        char bytes[] = "ab";
        assert(onData(bytes, 1, 2, &body) == 0);
        assert(onData(bytes, 2, SIZE_MAX, &body) == 0);
        assert(onData(bytes, 1, 1, &body) == 1);
        assert(onData(bytes, 1, 1, &body) == 0 && body.size() == UpdateList::MAX_BYTES);
    }
} // namespace

int main() {
    checkLimits();
    // A fresh disk cache suppresses the automatic network check.
    const auto now = std::time(nullptr);
    Fixture::write(CACHE_FILE, "checked " + std::to_string(now) + "\n00000001 8\n");
    Updates::observe(games, 3);
    Updates::start();
    auto initial = settled(Status::Cached);
    assert(initial.checkedAt == now && initial.available.size() == 1);
    assert(initial.available.front().installed == 4 && initial.available.front().latest == 8);
    assert(!Fixture::requests && Updates::hasUpdate(GAME));

    // Manual refresh bypasses cache age and preserves visible results in flight.
    Fixture::write(lookup, endpoint);
    Fixture::write(list, "<list>" + row + "<title><id>0005000E00000001</id><version>9</version></title>"
                                          "<title><id>0005000C00000002</id><version>99</version></title></list>");
    Fixture::pause = true;
    assert(Updates::refresh());
    waitUntil([] { return Fixture::waiting.load(); });
    assert(Updates::snapshot().status == Status::Checking && Updates::hasUpdate(GAME));
    assert(!Updates::refresh());
    Updates::start();
    Fixture::pause = false;
    auto online    = settled(Status::Online);
    assert(Fixture::requests == 2 && online.available.size() == 1 && online.available[0].latest == 16);
    auto good = Fixture::read(CACHE_FILE);
    assert(good.find("00000001 16\n") != std::string::npos);

    // Bad server and malformed payloads preserve the last good version list.
    Fixture::write(lookup, "<version>123</version><fqdn>host/path</fqdn>");
    assert(Updates::refresh());
    assert(settled(Status::OfflineCached).available.size() == 1 && Fixture::requests == 3);
    Fixture::write(lookup, endpoint);
    Fixture::write(list, "<list>" + row + "<title>");
    assert(Updates::refresh());
    auto stale = settled(Status::OfflineCached);
    assert(stale.checkedAt == online.checkedAt && Fixture::read(CACHE_FILE) == good);
    // A successful replacement removes badges, including previously available IDs.
    Fixture::write(list, "<list><title><id>0005000e00000002</id><version>8</version></title></list>");
    assert(Updates::refresh());
    assert(settled(Status::Online).available.front().titleId == GAME + 1);
    assert(!Updates::hasUpdate(GAME) && Updates::hasUpdate(GAME + 1));
    Updates::stop();

    // Offline startup distinguishes a usable old cache from no data.
    Fixture::offline = true;
    Fixture::write(CACHE_FILE, "checked 1\n00000001 12\n");
    Updates::start();
    Updates::observe(games, 3);
    assert(settled(Status::OfflineCached).available.size() == 1);
    Updates::stop();
    Fixture::write(CACHE_FILE, "");
    Updates::start();
    assert(settled(Status::Failed).available.empty() && !Updates::hasUpdate(GAME));

    // A transfer can be interrupted during launch. Restart without resurrecting
    // either a stale worker or previously observed game and update records.
    Fixture::offline = false;
    Fixture::pause   = true;
    assert(Updates::refresh());
    waitUntil([] { return Fixture::waiting.load(); });
    Updates::stop();
    assert(!Fixture::waiting && Updates::snapshot().status == Status::Idle && !Updates::refresh());
    assert(Fixture::read(CACHE_FILE).empty());
    Fixture::pause = false;
    Updates::start();
    assert(settled(Status::Online).available.empty());
    Updates::observe(games, 3);
    assert(Updates::hasUpdate(GAME + 1));
    Updates::stop();
    std::cout << "Update service and offline recovery PASS\n";
}
