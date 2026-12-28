// Exercise the production wishlist against an in-memory FAT-style filesystem.
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace {
    const std::string base      = "fs:/vol/external01/wiiu/launchiine";
    const auto current          = base + "/wishlist.txt";
    const auto staged           = base + "/wishlist.tmp";
    const auto previous         = base + "/wishlist.prev";
    const std::string validFile = "wishlist-v1\nU:AMKE01\nend\n";
    std::map<std::string, std::string> files;
    bool personal, shared = true;
    uint32_t account;
    unsigned reads, writes;
    enum class Fault { None,
                       Directory,
                       Read,
                       ShortRead,
                       ShortWrite,
                       Corrupt,
                       Verify,
                       RemoveOld,
                       Stage,
                       Commit,
                       Rollback };
    Fault fault;
} // namespace

namespace QuickSettings {
    bool personal() { return ::personal; }
    bool usesSharedStore() { return ::shared; }
} // namespace QuickSettings

namespace Accounts {
    uint32_t currentPersistentId() { return account; }
} // namespace Accounts

namespace FSUtils {
    bool CreateSubfolder(const char *) { return fault != Fault::Directory; }
    int LoadFileToMem(const char *name, uint8_t **bytes, uint32_t *size, uint32_t maxBytes) {
        assert(maxBytes > 49000 && maxBytes <= 51000);
        ++reads;
        if (fault == Fault::Read || (fault == Fault::Verify && name == staged)) {
            errno = EIO;
            return -1;
        }
        auto it = files.find(name);
        if (it == files.end()) {
            errno = ENOENT;
            return -1;
        }
        if (it->second.empty() || it->second.size() > maxBytes) return -2;
        *size  = it->second.size();
        *bytes = static_cast<uint8_t *>(std::malloc(*size));
        std::memcpy(*bytes, it->second.data(), *size);
        return *size - (fault == Fault::ShortRead);
    }
    int saveBufferToFile(const char *name, const void *bytes, uint32_t size) {
        ++writes;
        if (fault == Fault::ShortWrite) --size;
        files[name].assign(static_cast<const char *>(bytes), size);
        if (fault == Fault::Corrupt) files[name].back() = '?';
        return size;
    }
} // namespace FSUtils

namespace Wishlist {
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
        if ((fault == Fault::Stage && from == current) || (fault == Fault::Commit && from == staged) ||
            (fault == Fault::Rollback && to == current)) return -1;
        if (!files.count(from) || files.count(to)) return -1;
        files[to] = files.at(from);
        files.erase(from);
        return 0;
    }
} // namespace Wishlist

#include "game/Wishlist.cpp"

static void checkProfiles() {
    Wishlist::Store store;
    assert(!store.toggle("U:AMKE01"));
    assert(Wishlist::profilePath() == current && store.load(current));
    assert(store.keys().empty() && !writes && files.empty());
    assert(store.toggle("U:AMKE01") && files.at(current) == validFile);
    assert(store.toggle("W:RMCE01") && store.keys().size() == 2);
    assert(store.load(current) && store.keys().count("W:RMCE01"));
    assert(store.toggle("W:RMCE01") && files.at(current) == validFile);
    shared   = false;
    personal = true;
    account  = 0x80000001;
    assert(!store.toggle("U:AMKE01"));
    const auto path = Wishlist::profilePath();
    assert(path == base + "/profiles/80000001/wishlist.txt");
    assert(store.load(path) && store.keys().empty());
    assert(store.toggle("T:0005000012345678"));
    account = 0x80000002;
    assert(!store.toggle("U:AMKE01") && !store.load(path) && store.keys().empty());
    assert(store.load(Wishlist::profilePath()) && store.keys().empty());
    assert(store.toggle("W:ABC_21.1-1"));
    account = 0x80000001;
    assert(store.load(path) && store.keys().size() == 1 && store.keys().count("T:0005000012345678"));
    const auto oldReads = reads;
    for (uint32_t id : {uint32_t(0), UINT32_MAX}) {
        account = id;
        assert(Wishlist::profilePath().empty());
        assert(!store.load("") && !store.toggle("U:AMKE01") && store.keys().empty());
    }
    personal = false; // Recovery or a corrupt profile cannot redirect writes to shared.
    assert(Wishlist::profilePath().empty() && !store.load(current) && reads == oldReads);
    shared = true;
    assert(store.load(current) && store.keys().size() == 1 && files.at(current) == validFile);
    assert(store.toggle("U:AMKE01") && store.load(current) && store.keys().empty() && !files.count(previous));
}

static void checkFailures() {
    Wishlist::Store store;
    for (auto f : {Fault::Directory, Fault::Read, Fault::ShortRead, Fault::ShortWrite, Fault::Corrupt,
                   Fault::Verify, Fault::RemoveOld, Fault::Stage, Fault::Commit, Fault::Rollback}) {
        files = {{current, validFile}};
        assert(store.load(current));
        fault = f;
        assert(!store.toggle("W:RMCE01"));
        fault = Fault::None;
        assert(store.keys().size() == 1 && store.keys().count("U:AMKE01"));
        assert(!files.count(staged) && files.at(f == Fault::Rollback ? previous : current) == validFile);
        assert(store.load(current) && store.keys().count("U:AMKE01"));
        assert(store.toggle("W:RMCE01") && store.load(current) && store.keys().size() == 2);
    }

    files = {{previous, validFile}, {staged, "unfinished"}};
    assert(store.load(current) && store.keys().count("U:AMKE01"));
    fault = Fault::Commit;
    assert(!store.toggle("W:RMCE01") && files.at(previous) == validFile && !files.count(current));
    fault = Fault::None;
    assert(store.toggle("W:RMCE01") && files.count(current) && !files.count(previous));
    // A concurrent editor, removed card or damaged file must not be overwritten.
    const auto oldWrites = writes;
    files[current]       = validFile;
    assert(!store.toggle("U:AMKE01") && files.at(current) == validFile);
    files.clear();
    assert(!store.toggle("U:AMKE01") && writes == oldWrites);
}

static void checkLimits() {
    Wishlist::Store store;
    files.clear();
    assert(store.load(current));
    const auto oldWrites = writes;
    for (const std::string key : {"", "U:", "X:bad", "U:bad/key", "W:no\ntwo", "T:\r", "W: id", "U:\t"}) {
        assert(!store.toggle(key));
    }
    assert(!store.toggle(std::string("U:abc\0", 6)) && !store.toggle("W:" + std::string(47, 'A')));
    for (const std::string broken : {"", "wishlist-v2\nend\n", "wishlist-v1\nU:key\n", "wishlist-v1\nU:dup\nU:dup\nend\n",
                                     "wishlist-v1\nU:./\nend\n", "wishlist-v1\nend\ntrailing"}) {
        files = {{current, broken}, {previous, validFile}};
        assert(!store.load(current) && store.keys().empty() && !store.toggle("U:other"));
        assert(files.at(current) == broken && files.at(previous) == validFile);
        files = {{previous, broken}};
        assert(!store.load(current) && !store.toggle("W:demo"));
    }
    files = {{current, std::string(51000, 'A')}};
    assert(!store.load(current) && writes == oldWrites);
    std::string body = "wishlist-v1\n";
    for (size_t i = 0; i < 1024; ++i) body += "W:" + std::to_string(i) + "\n";
    files[current] = body + "W:overflow\nend\n";
    assert(!store.load(current) && store.keys().empty());
    files[current] = body + "end\n";
    assert(store.load(current) && store.keys().size() == 1024);
    assert(!store.toggle("U:full") && writes == oldWrites);
    assert(store.toggle("W:14") && store.toggle("U:" + std::string(46, 'A')));
    assert(store.load(current) && store.keys().size() == 1024 && !store.keys().count("W:14"));
}

int main() {
    checkProfiles();
    checkFailures();
    checkLimits();
    puts("Wishlist PASS for shared and private libraries, stale writes, damaged files and interrupted FAT swaps");
}
