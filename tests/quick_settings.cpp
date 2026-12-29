// In-memory FAT fixture. Compile the real parser, mutations and swap sequence.
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace {
    enum class Fault { None, Directory, Read, Write, Verify, Corrupt, RemoveOld, Purge, Stage, Commit, Rollback };
    Fault fault = Fault::None;
    std::map<std::string, std::string> files;
    const std::string path = "fs:/vol/external01/wiiu/launchiine/quick-settings.txt";
    const std::string stage = "fs:/vol/external01/wiiu/launchiine/quick-settings.tmp";
    const std::string previous = "fs:/vol/external01/wiiu/launchiine/quick-settings.prev";
    constexpr size_t settingsLimit = 2081; // Original 2 KiB + longest residents and world fields.
    unsigned reads = 0, writes = 0, allocations = 0;
} // namespace

namespace FSUtils {
    bool CreateSubfolder(const char *) {
        return fault != Fault::Directory;
    }

    int LoadFileToMem(const char *name, uint8_t **bytes, uint32_t *size, uint32_t maxBytes) {
        assert(maxBytes == settingsLimit);
        ++reads;
        if (fault == Fault::Read || (fault == Fault::Verify && name == stage)) {
            errno = EIO;
            return -1;
        }
        const auto it = files.find(name);
        if (it == files.end()) {
            errno = ENOENT;
            return -1;
        }
        if (it->second.empty() || it->second.size() > maxBytes) return -2;
        ++allocations;
        *size = it->second.size();
        *bytes = static_cast<uint8_t *>(std::malloc(*size));
        std::memcpy(*bytes, it->second.data(), *size);
        return *size;
    }

    int saveBufferToFile(const char *name, void *bytes, size_t size) {
        const std::string file(name);
        assert((file == stage || file == "fs:/vol/external01/wiiu/launchiine/profiles/80000001/quick-settings.tmp" ||
                file == "fs:/vol/external01/wiiu/launchiine/profiles/80000002/quick-settings.tmp") && size > 0);
        ++writes;
        if (fault == Fault::Write) --size;
        files[name].assign(static_cast<const char *>(bytes), size);
        if (fault == Fault::Corrupt) files[name].back() = '!';
        return size;
    }
} // namespace FSUtils

namespace QuickSettings {
    int remove(const char *name) {
        // Fail only the post-commit deletion. The pre-swap removal still
        // succeeds, even when a prior generation already exists.
        const std::string file(name);
        const auto dot = file.rfind('.');
        const bool purge = fault == Fault::Purge && dot != file.npos && file.substr(dot) == ".prev" &&
                           !files.count(file.substr(0, dot) + ".tmp") && files.count(file);
        if (purge || (fault == Fault::RemoveOld && name == previous)) {
            errno = EIO;
            return -1;
        }
        if (files.erase(name)) return 0;
        errno = ENOENT;
        return -1;
    }
    int rename(const char *from, const char *to) {
        if ((fault == Fault::Stage && from == path) || (fault == Fault::Commit && from == stage) ||
            (fault == Fault::Rollback && to == path)) {
            return -1;
        }
        if (!files.count(from) || files.count(to)) return -1;
        files[to] = files.at(from);
        files.erase(from);
        return 0;
    }
} // namespace QuickSettings

#define DEBUG_FUNCTION_LINE(...) ((void) 0)
#include "game/QuickSettings.cpp"
#include "menu/ProfileHandoff.h"

namespace Accounts {
    Identity identity;
    Identity currentIdentity() { return identity; }
    uint8_t selected = 1;
    uint8_t currentSlot() { return selected; }
}

namespace nn::pdm {
    struct PlayStats {
        uint64_t title_id;
        uint32_t playtime;
        uint16_t times_played;
    };
    std::vector<PlayStats> records;
    unsigned starts = 0, stops = 0, releases = 0, queries = 0;
    bool unavailable = false, failInit = false, failRead = false;
    int countDelta = 0;
    uint32_t Initialize() { ++starts; return failInit; }
    void Finalize() { ++stops; }
    uint32_t GetPlayStatsOfTitleId(PlayStats *data, uint32_t slot, uint64_t) {
        assert(slot == Accounts::selected);
        *data = records.front();
        return failRead;
    }
    uint32_t GetPlayStatsLength(uint32_t *count, uint32_t slot) {
        assert(slot == Accounts::selected);
        *count = records.size();
        return 0;
    }
    uint32_t GetPlayStats(uint32_t *amount, PlayStats *data, uint32_t slot, uint32_t count) {
        assert(slot == Accounts::selected && count == records.size());
        ++queries;
        std::copy(records.begin(), records.end(), data);
        *amount = count + countDelta;
        return failRead;
    }
}

using OSDynLoad_Module = void *;
constexpr int OS_DYNLOAD_OK = 0;
int OSDynLoad_Acquire(const char *name, OSDynLoad_Module *module) {
    assert(std::string(name) == "nn_pdm");
    *module = &nn::pdm::records;
    return 0;
}
void OSDynLoad_Release(OSDynLoad_Module handle) {
    assert(handle == &nn::pdm::records);
    ++nn::pdm::releases;
}
int OSDynLoad_FindExport(OSDynLoad_Module handle, bool data, const char *name, void **out) {
    using namespace nn::pdm;
    assert(handle == &records && !data);
    const std::string symbol = name;
    if (symbol == "Initialize__Q2_2nn3pdmFv") *out = reinterpret_cast<void *>(Initialize);
    else if (symbol == "Finalize__Q2_2nn3pdmFv") *out = reinterpret_cast<void *>(Finalize);
    else if (unavailable) return -1;
    else if (symbol == "GetPlayStatsOfTitleId__Q2_2nn3pdmFPQ3_2nn3pdm9PlayStatsiUL") *out = reinterpret_cast<void *>(GetPlayStatsOfTitleId);
    else if (symbol == "GetPlayStatsLength__Q2_2nn3pdmFPii") *out = reinterpret_cast<void *>(GetPlayStatsLength);
    else if (symbol == "GetPlayStats__Q2_2nn3pdmFPiPQ3_2nn3pdm9PlayStatsiT3") *out = reinterpret_cast<void *>(GetPlayStats);
    else return -1;
    return 0;
}
#include "game/PlayStats.cpp"

namespace {
    using namespace QuickSettings;
    constexpr uint64_t GAME = 0x0005000010000000ULL;
    constexpr uint64_t DEMO = 0x0005000210000000ULL;
    constexpr uint64_t APP = 0x0005000F10000000ULL;

    void restart() {
        store() = Store{};
    }

    void defaults() {
        const auto &state = get();
        assert(state.plaza == Plaza::Off && state.residents == Residents::Visitors && state.world == World::Automatic);
        assert(!state.ultraFast && state.hints == Hints::Auto && state.music && state.effects && state.motion && state.history);
        assert(state.favorites.empty() && state.recent.empty() && state.pinnedSearch.empty());
    }

    void persistence() {
        assert(!reads && !writes);
        defaults();
        const auto first = reads;
        defaults();
        assert(first && reads == first && files.empty());
        assert(setMusic(true) && setEffects(true) && setMotion(true) && setHistory(true) && setUltraFast(false) && setHints(Hints::Auto));
        assert(!setHints(static_cast<Hints>(42)) && clearRecent());
        for (auto id : {0ULL, 0x0005001010000000ULL, 0x0005003010000000ULL, 0x0005000E10000000ULL, 0x0005000C10000000ULL}) {
            assert(!remember(id) && !toggleFavorite(id));
        }
        assert(!writes && reads == first && files.empty());
        assert(setHints(Hints::Always) && !files.empty());
        restart();
        assert(get().hints == Hints::Always && get().music && get().motion && get().effects);
        assert(setMusic(false) && setMotion(false) && setEffects(false) && setHints(Hints::Off));
        for (auto id : {GAME, DEMO, APP}) {
            assert(toggleFavorite(id) && remember(id));
        }
        restart();
        assert(get().hints == Hints::Off && !get().music && !get().motion && !get().effects);
        assert(get().favorites == std::vector<uint64_t>({GAME, DEMO, APP}));
        assert(get().recent == std::vector<uint64_t>({APP, DEMO, GAME}));
        const auto before = writes;
        assert(remember(APP) && setMotion(false) && writes == before);
        assert(remember(DEMO) && toggleFavorite(GAME));
        restart();
        assert(get().favorites == std::vector<uint64_t>({DEMO, APP}));
        assert(get().recent == std::vector<uint64_t>({DEMO, APP, GAME}));
        assert(clearRecent());
        restart();
        assert(get().recent.empty() && get().favorites.size() == 2 && !get().music);
    }

    void historySetting() {
        files.clear();
        restart();
        assert(toggleFavorite(DEMO) && remember(GAME) && remember(APP));
        assert(setLayout(Layout::Rows) && setFirstRow(FirstRow::Recent));
        const auto old = files.at(path);
        fault = Fault::Commit;
        assert(!setHistory(false) && files.at(path) == old && get().firstRow == FirstRow::Recent);
        fault = Fault::None;
        assert(get().history && get().recent == std::vector<uint64_t>({APP, GAME}));
        restart();
        assert(get().history && get().recent.size() == 2);

        const auto before = writes;
        assert(setHistory(false) && writes == before + 1);
        assert(!get().history && get().recent.empty());
        assert(get().firstRow == FirstRow::Favorites && !setFirstRow(FirstRow::Recent));
        auto &saved = files.at(path);
        saved.replace(saved.find("first=favorites"), 15, "first=recent");
        restart();
        assert(get().firstRow == FirstRow::Favorites && !get().history && get().layout == Layout::Rows);
        assert(files.size() == 1 && files.at(path).find("recent=") == std::string::npos);
        restart();
        assert(!get().history && get().recent.empty() && get().favorites == std::vector<uint64_t>{DEMO});
        const auto readsBefore = reads;
        assert(remember(APP) && remember(GAME) && setHistory(false) && clearRecent());
        assert(get().recent.empty() && reads == readsBefore && writes == before + 1);
        assert(setMotion(false));
        restart();
        assert(!get().history && !get().motion && get().recent.empty());
        assert(setHistory(true));
        restart();
        assert(get().history && get().recent.empty() && remember(DEMO));
        restart();
        assert(get().recent == std::vector<uint64_t>{DEMO} && !get().motion);
    }

    void limits() {
        files.clear();
        restart();
        static_assert(MAX_FAVORITES == 60 && MAX_RECENT == 12);
        for (unsigned i = 0; i < MAX_FAVORITES; ++i) {
            assert(toggleFavorite(GAME + i) && remember(GAME + i));
        }
        restart();
        assert(get().favorites.size() == MAX_FAVORITES && get().recent.size() == MAX_RECENT);
        for (unsigned i = 0; i < MAX_RECENT; ++i) {
            assert(get().recent[i] == GAME + MAX_FAVORITES - i - 1);
        }
        const auto before = writes;
        assert(!toggleFavorite(APP) && writes == before && get().favorites.front() == GAME);
        assert(toggleFavorite(GAME) && toggleFavorite(APP));
        assert(remember(GAME + 48)); // move the oldest to the front without losing another
        restart();
        assert(get().favorites.back() == APP && get().favorites.front() == GAME + 1);
        assert(get().recent.size() == MAX_RECENT && get().recent.front() == GAME + 48 && get().recent.back() == GAME + 49);
        files.erase(previous); // malformed inputs with no fallback
        const auto full = files.at(path);
        auto overflow = full;
        overflow.insert(overflow.find("recent="), "favorite=0005000010000000\n");
        for (auto bad : {overflow, full.substr(0, full.size() - 4) + "recent=0005000010000000\nend\n"}) {
            files[path] = bad;
            restart();
            defaults();
            assert(!remember(APP) && files.at(path) == bad);
        }
    }

    void boundedReads() {
        const auto before = allocations;
        for (const auto &source : {path, previous}) {
            files.clear();
            files[source] = std::string(settingsLimit + 1, 'x');
            restart();
            defaults();
            assert(allocations == before && !remember(GAME) && files.at(source).size() == settingsLimit + 1);
        }
        files[previous].resize(settingsLimit);
        restart();
        defaults();
        assert(allocations == before + 1 && !remember(GAME));
    }

    void invalidFiles() {
        files.clear();
        restart();
        assert(setMusic(false));
        const auto valid = files.at(path);
        const auto prefix = valid.substr(0, valid.size() - 4);
        const auto noHistory = prefix.substr(0, prefix.find("history="));
        const std::string entry = "favorite=0005000010000000\n";
        const auto before = writes;
        for (const auto &bad : {std::string(), std::string(4096, 'x'), prefix, valid + '\0',
                                std::string("quick-v2") + valid.substr(8),
                                std::string("quick-v1\nhints=unknown\n") + valid.substr(valid.find("music=")),
                                std::string("quick-v1\nhints=auto\nmusic=2\n") + valid.substr(valid.find("effects=")),
                                noHistory + "end\n", noHistory + "history=2\nend\n",
                                noHistory + "history=0\nrecent=0005000010000000\nend\n",
                                prefix + "unknown=0\nend\n", prefix + entry + entry + "end\n",
                                prefix + "recent=0005001010000000\nend\n",
                                prefix + "favorite=000500001000000G\nend\n", prefix + "favorite=0005\nend\n"}) {
            files[path] = bad;
            restart();
            defaults();
            assert(!remember(GAME) && !setEffects(false) && files.at(path) == bad && writes == before);
        }
        files.clear();
        files[previous] = prefix;
        restart();
        defaults();
        assert(!toggleFavorite(GAME) && files.at(previous) == prefix && !files.count(path));
        files.clear();
        files[path] = valid;
        restart();
        files[path] = "external edit\n";
        assert(!remember(GAME) && files.at(path) == "external edit\n" && writes == before);
        assert(!get().music && get().recent.empty());
    }

    void pinnedSearch() {
        files.clear();
        restart();
        assert(setHints(Hints::Always));
        const auto v1 = files.at(path);
        const std::string query = "@usb Café = 東京 🏁";
        assert(setPinnedSearch(query));
        const auto v3 = files.at(path);
        assert(v3.find("quick-v3\nlayout=classic\nfirst=favorites\npin=" + query + "\nhints=always\n") == 0);
        restart();
        const auto saved = writes;
        assert(get().pinnedSearch == query && setPinnedSearch(query) && writes == saved);
        fault = Fault::Commit;
        assert(!setPinnedSearch("@snes") && files.at(path) == v3 && get().pinnedSearch == query);
        fault = Fault::None;
        assert(setPinnedSearch("") && files.at(path) == v1);
        assert(setLayout(Layout::Rows));
        const auto v2 = files.at(path);
        const std::string maxPin = std::string(MAX_PIN_BYTES - 4, 'x') + "🏁";
        assert(setPinnedSearch(maxPin));
        restart();
        assert(get().pinnedSearch == maxPin && get().layout == Layout::Rows);
        assert(setPinnedSearch("") && files.at(path) == v2);

        files.erase(previous); // malformed inputs with no fallback
        const auto before = writes;
        const std::vector<std::string> invalid{
            maxPin + "x", std::string("a\0b", 3), "a\nb", "\t", "\r", "\x7F", "\xC2\x81", "\u2028", "\u2029",
            "\x80", "\xC0\xAF", "\xC2", "\xDF-", "\xE0\x80\x80", "\xED\xA0\x80", "\xE2\x82",
            "\xF0\x80\x80\x80", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xFF"
        };
        for (const auto &bad : invalid) assert(!setPinnedSearch(bad));
        assert(files.at(path) == v2 && writes == before);
        auto broken = invalid;
        broken.emplace_back();
        broken.emplace_back("valid\npin=duplicate");
        for (const auto &bad : broken) {
            auto data = v3;
            data.replace(data.find(query), query.size(), bad);
            files[path] = data;
            restart();
            defaults();
            assert(!remember(GAME) && !setPinnedSearch(query) && files.at(path) == data && writes == before);
        }
    }

    void fastBootAndFallback() {
        files.clear();
        restart();
        assert(setUltraFast(true));
        const auto first = files.at(path);
        assert(first.find("quick-v4\nlayout=classic\nfirst=favorites\nfast=1\nhints=auto\n") == 0);
        restart();
        assert(get().ultraFast && get().motion && get().music && !usingPrevious());
        assert(setUltraFast(false) && files.at(path).find("quick-v1\n") == 0);
        assert(setLayout(Layout::Rows) && setPinnedSearch("@usb"));
        const auto regular = files.at(path);
        assert(setUltraFast(true) && files.at(previous) == regular);
        const auto fast = files.at(path);
        restart();
        assert(get().ultraFast && get().pinnedSearch == "@usb" && get().layout == Layout::Rows);
        assert(setUltraFast(false) && files.at(path) == regular && files.at(previous) == fast);
        for (const auto &bad : {std::string(), std::string("quick-v5\n"), regular.substr(0, regular.size() - 1),
                               std::string(2066, 'q'), std::string(first).replace(first.find("fast=1"), 6, "fast=?")}) {
            files[path] = bad;
            const auto snapshot = files;
            const auto before = writes;
            restart();
            assert(usingPrevious() && !usesSharedStore() && get().ultraFast && get().pinnedSearch == "@usb");
            assert(!remember(GAME) && !setUltraFast(false) && !toggleFavorite(GAME));
            assert(files == snapshot && writes == before);
        }
        // Exhaustively cut the active file at every byte. The verified
        // fallback is the only source and neither file may be modified.
        files[previous] = regular;
        files[stage] = first;
        const auto before = writes;
        for (size_t n = 0; n < fast.size(); ++n) {
            files[path] = fast.substr(0, n);
            const auto snapshot = files;
            restart();
            assert(usingPrevious() && !get().ultraFast && get().pinnedSearch == "@usb");
            assert(!setUltraFast(true) && !remember(GAME) && files == snapshot && writes == before);
        }
        files[path] = regular;
        restart();
        assert(!usingPrevious() && !get().ultraFast && setPinnedSearch(""));
        assert(!files.count(previous)); // unpinned queries cannot return through fallback
        assert(remember(GAME) && setHints(Hints::Off) && files.count(previous));
        assert(clearRecent() && !files.count(previous));
        assert(remember(GAME) && setUltraFast(true) && setHistory(false) && !files.count(previous));
        assert(setMotion(false) && files.count(previous));
        files[path] = "invalid";
        restart();
        assert(usingPrevious() && !get().history && get().recent.empty());
    }

    void plazaModes() {
        const std::string body = "hints=auto\nmusic=1\neffects=1\nmotion=0\nhistory=1\n"
                                 "favorite=0005000010000000\nrecent=0005000210000000\nend\n";
        const std::string classic = "layout=classic\nfirst=favorites\n";
        const std::string rows = "layout=rows\nfirst=recent\n";
        const std::string covers = "layout=covers\nfirst=library\n";
        const std::string pin = "pin=@usb Café\n";
        const std::string fast = "fast=1\n";
        const std::pair<Plaza, std::string> modes[] = {
            {Plaza::Background, "background"}, {Plaza::Companion, "companion"},
            {Plaza::Both, "both"}, {Plaza::Gallery, "gallery"}
        };
        // A round trip through any opt-in mode restores the original format
        // exactly, including layout, motion, pins, history and fast startup.
        for (const auto &legacy : {"quick-v1\n" + body, "quick-v2\n" + rows + body,
                                   "quick-v3\n" + covers + pin + body, "quick-v4\n" + rows + fast + body,
                                   "quick-v4\n" + classic + fast + pin + body}) {
            files = {{path, legacy}};
            restart();
            const auto before = writes;
            assert(get().plaza == Plaza::Off && setPlaza(Plaza::Off));
            assert(!setPlaza(static_cast<Plaza>(99)) && writes == before);
            for (const auto &[mode, word] : modes) {
                assert(setPlaza(mode));
                const auto saved = writes;
                const auto record = files.at(path);
                assert(record.find("quick-v5\nlayout=") == 0 && record.find("\nplaza=" + word + "\n") != record.npos);
                restart();
                assert(get().plaza == mode && !get().motion && setPlaza(mode) && writes == saved);
                assert(get().favorites == std::vector<uint64_t>{GAME} && get().recent == std::vector<uint64_t>{DEMO});
                assert(setPlaza(Plaza::Off) && files.at(path) == legacy);
            }
        }

        const auto prefix = "quick-v5\n" + classic;
        const auto valid = prefix + "plaza=gallery\n" + fast + pin + body;
        files = {{path, valid}};
        restart();
        assert(get().plaza == Plaza::Gallery && get().ultraFast && get().pinnedSearch == "@usb Café");
        fault = Fault::Commit;
        assert(!setPlaza(Plaza::Both) && get().plaza == Plaza::Gallery && files.at(path) == valid);
        fault = Fault::None;
        const auto before = writes;
        for (const auto &bad : {prefix + body, prefix + "plaza=off\n" + body, prefix + "plaza=other\n" + body,
                                prefix + "plaza=both\nplaza=gallery\n" + body, prefix + "plaza=both\nfast=0\n" + body,
                                prefix + fast + "plaza=both\n" + body, "quick-v6\n" + valid.substr(9),
                                "quick-v05\n" + valid.substr(9), "quick-v4\n" + classic + "plaza=both\n" + fast + body}) {
            files = {{path, bad}};
            restart();
            defaults();
            assert(!setPlaza(Plaza::Companion) && !remember(GAME) && files.at(path) == bad && writes == before);
        }
        files[previous] = valid;
        for (size_t cut = 0; cut < valid.size(); ++cut) {
            files[path] = valid.substr(0, cut);
            restart();
            assert(usingPrevious() && get().plaza == Plaza::Gallery && !setPlaza(Plaza::Off));
            assert(files.at(path) == valid.substr(0, cut) && files.at(previous) == valid && writes == before);
        }
        files.erase(path);
        restart();
        assert(get().plaza == Plaza::Gallery && setPlaza(Plaza::Companion));
        const auto snapshot = files;
        useRecoveryDefaults();
        assert(get().plaza == Plaza::Off && !setPlaza(Plaza::Both) && files == snapshot);
        selectUser(0);
        assert(get().plaza == Plaza::Companion);
    }

    void plazaResidents() {
        const std::string body = "hints=always\nmusic=1\neffects=1\nmotion=1\nhistory=1\nend\n";
        const std::string layout = "layout=classic\nfirst=favorites\n";
        const std::string prefix = "quick-v6\n" + layout;
        const std::string plaza = "plaza=both\n";
        const std::string fast = "fast=1\npin=@usb Café\n";
        const std::pair<Residents, std::string> choices[] = {
            {Residents::Heroes, "heroes"}, {Residents::Mixed, "mixed"}, {Residents::Custom, "custom"}
        };
        for (const auto &legacy : {"quick-v1\n" + body, "quick-v2\nlayout=rows\nfirst=recent\n" + body,
                                   "quick-v3\n" + layout + "pin=@usb\n" + body, "quick-v4\n" + layout + fast + body,
                                   "quick-v5\n" + layout + plaza + fast + body}) {
            files = {{path, legacy}};
            restart();
            const auto before = writes;
            assert(get().residents == Residents::Visitors && setResidents(Residents::Visitors));
            assert(!setResidents(static_cast<Residents>(7)) && writes == before);
            for (const auto &[mode, label] : choices) {
                assert(setResidents(mode));
                const auto saved = writes;
                const auto record = files.at(path);
                assert(record.find("quick-v6\n") == 0 && record.find("\nresidents=" + label + "\n") != record.npos);
                if (legacy.find("quick-v5") == 0) assert(record == prefix + plaza + "residents=" + label + "\n" + fast + body);
                if (legacy.find("quick-v1") == 0) assert(record == prefix + "residents=" + label + "\n" + body);
                restart();
                assert(get().residents == mode && setResidents(mode) && writes == saved);
                assert(setResidents(Residents::Visitors) && files.at(path) == legacy);
            }
        }
        const auto valid = prefix + "residents=mixed\n" + fast + body;
        files = {{path, valid}};
        restart();
        assert(get().residents == Residents::Mixed && get().plaza == Plaza::Off && get().ultraFast);
        fault = Fault::Commit;
        assert(!setResidents(Residents::Heroes) && files.at(path) == valid && get().residents == Residents::Mixed);
        fault = Fault::None;
        assert(setPlaza(Plaza::Both) && setPlaza(Plaza::Off) && files.at(path) == valid);
        const auto before = writes;
        for (const auto &bad : {prefix + body, prefix + "residents=visitors\n" + body,
                                prefix + "residents=other\n" + body, prefix + "residents=heroes\nresidents=mixed\n" + body,
                                prefix + "residents=heroes\n" + plaza + body, prefix + fast + "residents=mixed\n" + body,
                                "quick-v5\n" + layout + plaza + "residents=heroes\n" + body, "quick-v7\n" + valid.substr(9)}) {
            files = {{path, bad}};
            restart();
            defaults();
            assert(!setResidents(Residents::Mixed) && !remember(GAME) && files.at(path) == bad);
        }
        files[previous] = valid;
        for (size_t cut = 0; cut < valid.size(); ++cut) {
            files[path] = valid.substr(0, cut);
            restart();
            assert(usingPrevious() && get().residents == Residents::Mixed && !setResidents(Residents::Visitors));
            assert(files.at(path) == valid.substr(0, cut) && files.at(previous) == valid && writes == before);
        }
        useRecoveryDefaults();
        assert(get().residents == Residents::Visitors && !setResidents(Residents::Custom) && writes == before);
        selectUser(0);
    }

    void plazaScenes() {
        const std::string body = "hints=always\nmusic=1\neffects=1\nmotion=0\nhistory=1\nend\n";
        const std::string layout = "layout=classic\nfirst=favorites\n";
        const std::string prefix = "quick-v7\n" + layout;
        const std::string plaza = "plaza=both\n";
        const std::string cast = "residents=custom\n";
        const std::string fast = "fast=1\npin=@usb Café\n";
        const std::pair<World, std::string> choices[] = {
            {World::Courtyard, "courtyard"}, {World::Market, "market"}, {World::Sky, "sky"}, {World::Night, "night"}
        };
        for (const auto &legacy : {"quick-v1\n" + body, "quick-v2\nlayout=rows\nfirst=recent\n" + body,
                                   "quick-v3\n" + layout + "pin=@usb\n" + body, "quick-v4\n" + layout + fast + body,
                                   "quick-v5\n" + layout + plaza + body, "quick-v6\n" + layout + cast + body,
                                   "quick-v6\n" + layout + plaza + cast + fast + body}) {
            files = {{path, legacy}};
            restart();
            const auto before = writes;
            assert(get().world == World::Automatic && setWorld(World::Automatic));
            assert(!setWorld(static_cast<World>(5)) && writes == before);
            for (const auto &[scene, label] : choices) {
                assert(setWorld(scene));
                const auto saved = writes;
                const auto record = files.at(path);
                const auto line = "world=" + label + "\n";
                assert(record.find("quick-v7\n") == 0 && record.find("\n" + line) != record.npos);
                if (legacy.find("quick-v1") == 0) assert(record == prefix + line + body);
                if (legacy.find(plaza + cast) != legacy.npos) assert(record == prefix + plaza + cast + line + fast + body);
                restart();
                assert(get().world == scene && !get().motion && setWorld(scene) && writes == saved);
                assert(setWorld(World::Automatic) && files.at(path) == legacy);
            }
        }
        const auto valid = prefix + cast + "world=sky\n" + fast + body;
        files = {{path, valid}};
        restart();
        assert(get().residents == Residents::Custom && get().plaza == Plaza::Off && get().world == World::Sky);
        fault = Fault::Commit;
        assert(!setWorld(World::Night) && files.at(path) == valid && get().world == World::Sky);
        fault = Fault::None;
        assert(setPlaza(Plaza::Gallery) && setResidents(Residents::Visitors));
        restart();
        assert(get().plaza == Plaza::Gallery && get().world == World::Sky && get().residents == Residents::Visitors);
        assert(setPlaza(Plaza::Off) && setResidents(Residents::Custom) && files.at(path) == valid);
        const auto before = writes;
        for (const auto &bad : {prefix + body, prefix + "world=automatic\n" + body, prefix + "world=other\n" + body,
                                prefix + "world=sky\nworld=market\n" + body, prefix + "world=sky\n" + cast + body,
                                prefix + fast + "world=market\n" + body, "quick-v6\n" + valid.substr(9),
                                "quick-v8\n" + valid.substr(9)}) {
            files = {{path, bad}};
            restart();
            defaults();
            assert(!setWorld(World::Night) && !remember(GAME) && files.at(path) == bad && writes == before);
        }
        files[previous] = valid;
        for (size_t cut = 0; cut < valid.size(); ++cut) {
            files[path] = valid.substr(0, cut);
            restart();
            assert(usingPrevious() && get().world == World::Sky && !setWorld(World::Automatic));
            assert(files.at(path) == valid.substr(0, cut) && files.at(previous) == valid && writes == before);
        }
        files.erase(path);
        restart();
        assert(get().world == World::Sky && setWorld(World::Market));
        const auto snapshot = files;
        useRecoveryDefaults();
        assert(get().world == World::Automatic && !setWorld(World::Night) && files == snapshot);
        selectUser(0);
        assert(get().world == World::Market);
    }

    void privacyRollback() {
        for (bool missingPrimary : {false, true}) {
            files.clear();
            restart();
            assert(remember(GAME) && setPinnedSearch("@usb") && setMusic(false));
            const auto original = files.at(path);
            if (missingPrimary) {
                files[previous] = original;
                files.erase(path);
                restart();
            }
            fault = Fault::Purge;
            assert(!clearRecent() && !setHistory(false) && !setPinnedSearch("") && !setPinnedSearch("@gba"));
            assert(!files.count(stage) && files.size() == 1 && files.at(missingPrimary ? previous : path) == original);
            fault = Fault::None;
            restart();
            assert(get().history && get().recent == std::vector<uint64_t>{GAME} && get().pinnedSearch == "@usb");
            assert(clearRecent() && !files.count(previous) && !files.count(stage));
            files[path] = "truncated";
            restart();
            assert(!usingPrevious() && get().recent.empty());
        }

        files.clear();
        restart();
        selectUser(0x80000001);
        assert(setPersonal(true) && remember(GAME));
        const std::string profile = "fs:/vol/external01/wiiu/launchiine/profiles/80000001/quick-settings.";
        const auto original = files.at(profile + "txt");
        fault = Fault::Purge;
        assert(!setPersonal(false) && personal() && files.at(profile + "txt") == original);
        assert(!files.count(profile + "tmp") && !files.count(profile + "prev"));
        fault = Fault::None;
        assert(setPersonal(false) && !personal() && !files.count(profile + "prev"));
        // An interrupted cleanup and a truncated opted-out record must
        // never publish the dormant account's recent launches.
        files[profile + "prev"] = original;
        for (const auto &damaged : {std::string("personal=0\nquick-v1\n"), std::string("personal=0"),
                                    std::string("personal=0\r\n"), std::string(), std::string("personal=0\n") + std::string(settingsLimit, '?')}) {
            files[profile + "txt"] = damaged;
            const auto snapshot = files;
            const auto before = reads;
            selectUser(0x80000001);
            assert(!usingPrevious() && !canPersonalize() && !usesSharedStore() && get().recent.empty());
            assert(!remember(GAME) && reads == before + 1 && files == snapshot);
        }
        selectUser(0);
    }

    void players() {
        files.clear();
        restart();
        selectUser(0);
        assert(!canPersonalize() && !setPersonal(true));
        assert(setLayout(Layout::Rows) && setFirstRow(FirstRow::Library));
        assert(!setLayout(static_cast<Layout>(12)) && !setFirstRow(static_cast<FirstRow>(17)));
        assert(toggleFavorite(DEMO) && remember(GAME) && setMusic(false));
        assert(setPlaza(Plaza::Both) && setResidents(Residents::Mixed) && setPinnedSearch("@snes"));
        assert(setWorld(World::Night));
        const auto shared = files.at(path);
        restart();
        selectUser(0x80000001);
        assert(canPersonalize() && !personal() && files.size() == 2 && files.count(previous));
        fault = Fault::Write;
        assert(!setPersonal(true) && !personal() && files.size() == 2 && files.count(previous));
        fault = Fault::None;
        assert(get().pinnedSearch == "@snes");
        assert(setPersonal(true) && personal() && get().recent.empty() && get().favorites.empty() && get().pinnedSearch.empty());
        assert(get().plaza == Plaza::Both && setPlaza(Plaza::Background));
        assert(get().residents == Residents::Mixed && setResidents(Residents::Visitors));
        assert(get().world == World::Night && setWorld(World::Automatic));
        const std::string firstPin(MAX_PIN_BYTES, 'a');
        assert(setPinnedSearch(firstPin));
        assert(get().layout == Layout::Rows && get().firstRow == FirstRow::Library && !get().music);
        assert(setLayout(Layout::Covers) && setFirstRow(FirstRow::Recent) && setMusic(true) && setUltraFast(true));
        for (unsigned i = 0; i < MAX_FAVORITES; ++i) {
            assert(toggleFavorite(GAME + i) && remember(GAME + i));
        }
        assert(setLayout(Layout::Classic) && setFirstRow(FirstRow::Favorites) && setHints(Hints::Always));
        // The longest plaza mode, full lists, pin, fast flag and profile prefix
        // leave two bytes under the original 2 KiB cap.
        const std::string account = "fs:/vol/external01/wiiu/launchiine/profiles/80000001/quick-settings.";
        assert(files.at(account + "txt").size() == 2046 && files.count(account + "prev"));
        assert(setResidents(Residents::Heroes) && files.at(account + "txt").size() == 2063);
        assert(setWorld(World::Courtyard) && files.at(account + "txt").size() == settingsLimit - 2);
        selectUser(0x80000001);
        assert(personal() && get().residents == Residents::Heroes && get().favorites.size() == MAX_FAVORITES);
        assert(setLayout(Layout::Covers) && setFirstRow(FirstRow::Recent));
        selectUser(0x80000002);
        assert(!personal() && !get().ultraFast && get().favorites == std::vector<uint64_t>{DEMO});
        assert(setPersonal(true) && !get().music && get().recent.empty() && get().favorites.empty());
        assert(get().plaza == Plaza::Both && setPlaza(Plaza::Gallery));
        assert(get().residents == Residents::Mixed && setResidents(Residents::Custom));
        assert(get().world == World::Night && setWorld(World::Sky));
        assert(get().pinnedSearch.empty() && setPinnedSearch("@gba"));
        assert(toggleFavorite(APP) && setMotion(false) && remember(DEMO));
        selectUser(0x80000001);
        assert(personal() && get().ultraFast && get().music && get().motion && get().layout == Layout::Covers && get().firstRow == FirstRow::Recent);
        assert(get().favorites.size() == MAX_FAVORITES && get().recent.size() == MAX_RECENT);
        assert(get().pinnedSearch == firstPin && get().plaza == Plaza::Background && get().residents == Residents::Heroes);
        assert(get().world == World::Courtyard);
        assert(setPersonal(false) && !personal() && get().favorites == std::vector<uint64_t>{DEMO});
        assert(!files.count(account + "prev"));
        selectUser(0x80000001);
        assert(!personal() && setPersonal(true) && get().favorites.size() == MAX_FAVORITES);
        assert(get().pinnedSearch == firstPin && get().plaza == Plaza::Background && get().residents == Residents::Heroes);
        assert(get().world == World::Courtyard);
        assert(files.size() == 5 && files.at(path) == shared && files.count(previous));
        selectUser(0x80000002);
        assert(get().residents == Residents::Custom && get().world == World::Sky);
        assert(personal() && get().plaza == Plaza::Gallery && !get().motion && get().favorites == std::vector<uint64_t>{APP});
        assert(get().recent == std::vector<uint64_t>{DEMO});
        const std::string playerFile = "fs:/vol/external01/wiiu/launchiine/profiles/80000002/quick-settings.txt";
        auto old = files.at(playerFile);
        const auto backup = playerFile.substr(0, playerFile.size() - 3) + "prev";
        files[backup] = old;
        files.erase(playerFile);
        selectUser(0x80000002);
        assert(personal() && get().recent.front() == DEMO && get().pinnedSearch == "@gba");
        assert(setEffects(false) && files.count(playerFile) && files.at(backup) == old);
        files[playerFile] = "personal=1\nquick-v2\nlayout=invalid\n";
        selectUser(0x80000002);
        assert(!canPersonalize() && !remember(GAME) && !toggleFavorite(GAME) && files.at(path) == shared);
        assert(usingPrevious() && get().recent.front() == DEMO && get().pinnedSearch == "@gba");
        // An inactive backup must never publish dormant favorites or history.
        files[backup].replace(0, 10, "personal=0");
        selectUser(0x80000002);
        assert(!usingPrevious() && !canPersonalize() && get().favorites.empty() && get().recent.empty());
        files[playerFile] = old;
        const auto snapshot = files;
        const auto readsBefore = reads;
        // An ACT outage must not switch a personal user to writable shared
        // history, even if later ACT reads succeed during the same session.
        Accounts::identity = {};
        auto unavailable = ProfileHandoff::start();
        assert(!unavailable.active() && !usesSharedStore());
        Accounts::identity = {2, 0x80000002};
        assert(ProfileHandoff::matchesSession(unavailable, Accounts::currentIdentity()));
        assert(!usesSharedStore() && !toggleFavorite(GAME) && remember(GAME));
        assert(readsBefore == reads && files == snapshot);
        Accounts::identity = {0, 0, true};
        assert(ProfileHandoff::start().unselected && !usesSharedStore());
        assert(!toggleFavorite(GAME) && remember(GAME) && files == snapshot);
        useRecoveryDefaults();
        assert(!canPersonalize() && !personal() && !get().history && !get().motion && !get().music && !get().effects);
        assert(get().layout == Layout::Classic && get().favorites.empty() && get().recent.empty());
        assert(get().pinnedSearch.empty() && !setPinnedSearch("temporary"));
        assert(!setPersonal(true) && !setMusic(true) && !toggleFavorite(DEMO) && remember(GAME));
        assert(readsBefore == reads && files == snapshot);
        Accounts::identity = {2, 0x80000002};
        assert(ProfileHandoff::start().active());
        assert(personal() && get().favorites == std::vector<uint64_t>{APP});
        selectUser(UINT32_MAX);
        assert(!canPersonalize() && !personal() && files == snapshot);
    }

    void activity() {
        using namespace nn::pdm;
        const auto snapshot = files;
        Accounts::selected = 0;
        assert(!::PlayStats::forTitle(GAME) && !::PlayStats::mostPlayed() && !starts);
        Accounts::selected = 12;
        assert(!::PlayStats::forTitle(APP) && !starts);
        assert(::PlayStats::mostPlayed()->empty() && !queries);
        records = {{GAME, 240, 2}, {APP, 9999, 5}, {DEMO, 240, 3}, {GAME + 1, 0, 0}};
        auto selected = ::PlayStats::forTitle(GAME);
        assert(selected && selected->minutes == 240 && selected->timesPlayed == 2 && selected->id == GAME);
        assert(!::PlayStats::forTitle(DEMO)); // OS returned a mismatched record
        auto list = ::PlayStats::mostPlayed();
        assert(list && list->size() == 2 && list->front().id == DEMO && list->back().id == GAME);
        for (unsigned i = 2; i < 25; ++i) records.push_back({GAME + i, i, 1});
        list = ::PlayStats::mostPlayed();
        assert(list && list->size() == 10 && list->back().minutes == 17 && queries == 2);
        unavailable = true;
        assert(!::PlayStats::mostPlayed() && !::PlayStats::forTitle(GAME));
        unavailable = false;
        failRead = true;
        assert(!::PlayStats::mostPlayed() && !::PlayStats::forTitle(GAME));
        failRead = false;
        for (int delta : {-1, 1}) {
            countDelta = delta;
            assert(!::PlayStats::mostPlayed());
        }
        countDelta = 0;
        records.resize(4097);
        assert(!::PlayStats::mostPlayed() && queries == 5);
        assert(starts == stops && stops == releases);
        failInit = true;
        assert(!::PlayStats::mostPlayed() && starts == stops + 1 && starts == releases);
        assert(snapshot == files);
    }

    void interruptedSwap() {
        files.clear();
        restart();
        assert(setMotion(false) && toggleFavorite(GAME) && remember(APP));
        const auto old = files.at(path);
        for (auto fail : {Fault::Directory, Fault::Read, Fault::Write, Fault::Verify, Fault::Corrupt,
                          Fault::RemoveOld, Fault::Stage, Fault::Commit, Fault::Rollback}) {
            fault = fail;
            assert(!remember(DEMO));
            assert(!get().motion && get().recent.front() == APP && get().favorites.front() == GAME);
            assert(files.at(fail == Fault::Rollback ? previous : path) == old && !files.count(stage));
            fault = Fault::None;
            restart();
            assert(!get().motion && get().recent.front() == APP && get().favorites.front() == GAME);
        }
        // Power cut after moving the original. Ignore the uncommitted stage.
        assert(!files.count(path));
        files[stage] = "damaged";
        restart();
        assert(!get().motion && files.at(previous) == old);
        fault = Fault::Commit;
        assert(!clearRecent() && files.at(previous) == old && !files.count(path));
        fault = Fault::None;
        assert(clearRecent() && files.size() == 1 && files.count(path));
        // Power cut after the new file was installed.
        files[previous] = old;
        restart();
        assert(get().recent.empty() && get().favorites.front() == GAME && !get().motion);
    }
} // namespace

int main() {
    persistence();
    historySetting();
    limits();
    boundedReads();
    invalidFiles();
    interruptedSwap();
    pinnedSearch();
    fastBootAndFallback();
    plazaModes();
    plazaResidents();
    plazaScenes();
    privacyRollback();
    players();
    activity();
    std::puts("Quick settings PASS (v1-v7, plaza modes, residents and scenes, fast startup, per-account fallback, every truncated prefix, UTF-8 pins, history, failures and interrupted swaps)");
}
