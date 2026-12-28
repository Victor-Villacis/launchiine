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
    enum class Fault { None, Directory, Read, Write, Verify, Corrupt, RemoveOld, Stage, Commit, Rollback };
    Fault fault = Fault::None;
    std::map<std::string, std::string> files;
    const std::string path = "fs:/vol/external01/wiiu/launchiine/quick-settings.txt";
    const std::string stage = "fs:/vol/external01/wiiu/launchiine/quick-settings.tmp";
    const std::string previous = "fs:/vol/external01/wiiu/launchiine/quick-settings.prev";
    unsigned reads = 0, writes = 0, allocations = 0;
} // namespace

namespace FSUtils {
    bool CreateSubfolder(const char *) {
        return fault != Fault::Directory;
    }

    int LoadFileToMem(const char *name, uint8_t **bytes, uint32_t *size, uint32_t maxBytes) {
        assert(maxBytes == 2048);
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
        assert(name == stage && size > 0);
        ++writes;
        if (fault == Fault::Write) --size;
        files[name].assign(static_cast<const char *>(bytes), size);
        if (fault == Fault::Corrupt) files[name].back() = '!';
        return size;
    }
} // namespace FSUtils

namespace QuickSettings {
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
        assert(state.hints == Hints::Auto && state.music && state.effects && state.motion && state.history);
        assert(state.favorites.empty() && state.recent.empty());
    }

    void persistence() {
        assert(!reads && !writes);
        defaults();
        const auto first = reads;
        defaults();
        assert(first && reads == first && files.empty());
        assert(setMusic(true) && setEffects(true) && setMotion(true) && setHistory(true) && setHints(Hints::Auto));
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
        const auto old = files.at(path);
        fault = Fault::Commit;
        assert(!setHistory(false) && files.at(path) == old);
        fault = Fault::None;
        assert(get().history && get().recent == std::vector<uint64_t>({APP, GAME}));
        restart();
        assert(get().history && get().recent.size() == 2);

        const auto before = writes;
        assert(setHistory(false) && writes == before + 1);
        assert(!get().history && get().recent.empty());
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
            files[source] = std::string(2049, 'x');
            restart();
            defaults();
            assert(allocations == before && !remember(GAME) && files.at(source).size() == 2049);
        }
        files[previous].resize(2048);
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
    std::puts("Quick settings PASS (lazy load, game lists, history opt-out, invalid data, write failures and interrupted swaps)");
}
