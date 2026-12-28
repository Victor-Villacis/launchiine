// Exercise the production folder and ordering code against the in-memory SD.
// The fake volume refuses rename-overwrite, like a FAT driver can.
#include "game/Folders.cpp"
#include "gui/PickerIndex.h"
#include <cerrno>
#include <numeric>

namespace GridOrder {
    enum class Failure { None,
                         Open,
                         ShortWrite,
                         Corrupt,
                         Stage,
                         Commit,
                         Restore };
    static Failure failure = Failure::None;

    namespace FSUtils {
        using ::FSUtils::CreateSubfolder;
        int LoadFileToMem(const char *path, uint8_t **data, uint32_t *size) {
            if (failure == Failure::Open) {
                errno = EIO;
                return -1;
            }
            int result = ::FSUtils::LoadFileToMem(path, data, size);
            if (result < 0) errno = ENOENT;
            return result;
        }
        int saveBufferToFile(const char *path, const void *data, size_t size) {
            if (failure == Failure::ShortWrite) --size;
            auto result = ::FSUtils::saveBufferToFile(path, data, size);
            if (failure == Failure::Corrupt) sim::files.at(path).back() = '!';
            return result;
        }
    } // namespace FSUtils

    int remove(const char *path) {
        if (sim::files.erase(path)) return 0;
        errno = ENOENT;
        return -1;
    }
    int rename(const char *from, const char *to) {
        const std::string source = from;
        if ((failure == Failure::Stage && source.find(".txt") != std::string::npos) ||
            (failure == Failure::Commit && source.find(".tmp") != std::string::npos) ||
            (failure == Failure::Restore && source.find(".txt") == std::string::npos)) {
            errno = EIO;
            return -1;
        }
        auto it = sim::files.find(source);
        if (it == sim::files.end() || sim::files.count(to)) return -1;
        sim::files.emplace(to, std::move(it->second));
        sim::files.erase(it);
        return 0;
    }
} // namespace GridOrder

#include "game/GridOrder.cpp"

namespace {
    using namespace GridOrder;
    using namespace Folders;
    using sim::gameId;

    void reboot() {
        store() = Store{};
        sLoaded = false;
        sMoved.clear();
        sUserFolders.clear();
        sStorage.clear();
        sColors.clear();
    }

    void observe(uint64_t id, const char *device, const std::string &path = {}) {
        gameInfo item{};
        item.titleId  = id;
        item.gamePath = path;
        std::strncpy(item.mcpInfo.indexedDevice, device, sizeof(item.mcpInfo.indexedDevice));
        observeStorage(item);
    }

    void categories() {
        // Upgrade from a legacy folder file. Keep explicit main-grid moves,
        // a user folder with a colliding label and a still-unseen assignment.
        const std::string original =
                "folder\tFFFF000100000001\tUSB games\n"
                "move\t0005000010000002\t0000000000000000\n"
                "move\t0005000010000003\tFFFF000100000001\n"
                "move\t0005000010000004\tFFFF000100000001\n";
        sim::files[FOLDERS_FILE] = {original.begin(), original.end()};
        constexpr auto user      = USER_FOLDER_BASE + 1;
        observe(gameId(0), "usb");
        observe(gameId(1), "", "/vol/storage_mlc01/usr/title");
        observe(gameId(2), "usb01");
        observe(gameId(3), "usb01");
        observe(gameId(5), "other");
        observe(sim::hbId(0), "mlc01");
        assert(!automatic() && folderOf(gameId(0)) == 0);
        assert(folderOf(gameId(3)) == user);
        assert(setAutomatic(true));
        assert(folderOf(gameId(0)) == FOLDER_USB);
        assert(folderOf(gameId(1)) == FOLDER_CONSOLE);
        assert(folderOf(gameId(2)) == 0);
        assert(folderOf(gameId(3)) == user);
        assert(folderOf(gameId(4)) == user);
        assert(folderOf(gameId(5)) == 0);
        assert(folderOf(sim::hbId(0)) == FOLDER_HOMEBREW);
        assert(folderOf(0x0005001010000000ULL) == FOLDER_SYSTEM);
        assert(folderName(FOLDER_USB) == folderName(user));
        assert(folderName(FOLDER_CONSOLE) == "Console games");
        assert(sim::files.at(FOLDERS_FILE) == Bytes(original.begin(), original.end()));

        reboot();
        assert(automatic());
        assert(folderOf(gameId(0)) == 0); // location not inferred from stale state
        observe(gameId(0), "", "/vol/storage_usb01/usr/title");
        assert(folderOf(gameId(0)) == FOLDER_USB);
        moveTo(gameId(0), 0);
        assert(setAutomatic(false) && setAutomatic(true));
        assert(folderOf(gameId(0)) == 0);
        moveTo(gameId(0), naturalFolder(gameId(0)));
        assert(folderOf(gameId(0)) == FOLDER_USB);
        assert(setAutomatic(false));
        assert(folderOf(gameId(0)) == 0);
        moveTo(gameId(3), 0);
        assert(userFolders().size() == 1); // hidden USB title still belongs here
        assert(setAutomatic(true));
        observe(gameId(3), "usb");
        observe(gameId(4), "usb");
        assert(folderOf(gameId(3)) == 0 && folderOf(gameId(4)) == user);
        deleteFolder(user);
        assert(folderOf(gameId(4)) == 0);
    }

    void ordering() {
        const auto one = gameId(1), two = gameId(2), three = gameId(3), four = gameId(4);
        Order visible{one, two, three};
        assert(!hasCustom(0));
        assert(!GridOrder::move(0, visible, four, 0));
        assert(!GridOrder::move(0, visible, one, 3));
        assert(!GridOrder::move(0, {one, two, one}, one, 1));
        assert(!GridOrder::move(FOLDER_USB, {one, FOLDER_SYSTEM}, one, 1));

        assert(GridOrder::move(0, visible, three, 0));
        GridOrder::apply(0, visible);
        assert((visible == Order{three, one, two}));
        assert(GridOrder::move(FOLDER_USB, visible, three, 2));
        reboot();
        assert(hasCustom(0) && hasCustom(FOLDER_USB));
        // The middle entry is absent at startup. Do not lose its saved slot.
        visible = {two, three, four};
        GridOrder::apply(0, visible);
        assert((visible == Order{three, two, four}));
        assert(GridOrder::move(0, visible, two, 0));
        reboot();
        visible = {one, two, three, four};
        GridOrder::apply(0, visible);
        assert((visible == Order{two, one, three, four}));
        assert(reset(0));
        assert(!hasCustom(0) && hasCustom(FOLDER_USB) && automatic());
        GridOrder::apply(FOLDER_USB, visible);
        assert((visible == Order{one, two, three, four}));

        // New folders must not inherit a deleted folder's saved positions.
        auto folder = createFolder("Racing");
        assert(GridOrder::move(0, {FOLDER_USB, folder}, folder, 0));
        deleteFolder(folder);
        assert(createFolder("Puzzle") != folder);
        Order many(700);
        std::iota(many.begin(), many.end(), gameId(0));
        assert(GridOrder::move(0, many, gameId(699), 0));
        reboot();
        GridOrder::apply(0, many);
        assert(many.size() == 700 && many.front() == gameId(699) && many.back() == gameId(698));
    }

    void writeFailures() {
        const auto original = sim::files.at(CURRENT);
        for (auto fail : {Failure::ShortWrite, Failure::Corrupt, Failure::Stage, Failure::Commit, Failure::Restore}) {
            failure = fail;
            assert(!setAutomatic(false));
            assert(automatic() && hasCustom(0));
            assert(sim::files.at(fail == Failure::Restore ? PREVIOUS : CURRENT) == original);
            failure = Failure::None;
            reboot();
            assert(automatic() && hasCustom(0));
        }
        // A successful edit after an interrupted rename recovers the primary.
        assert(setAutomatic(false) && !sim::files.count(PREVIOUS));
        failure = Failure::Open;
        reboot();
        failure = Failure::None;
        assert(!setAutomatic(true));
        reboot();
        assert(hasCustom(0));
        for (const std::string bad : {
                     "grid-v2\t1\nend\n",
                     "grid-v1\t1\n",
                     "grid-v1\t1\n0000000000000000\t0005000010000001\n0000000000000000\t0005000010000001\nend\n",
                     "grid-v1\t1\n0000000000000000\tINVALID000000000\nend\n"}) {
            sim::files[CURRENT] = {bad.begin(), bad.end()};
            reboot();
            assert(!automatic() && !hasCustom(0) && !setAutomatic(true));
            assert(sim::files.at(CURRENT) == Bytes(bad.begin(), bad.end()));
        }
    }
} // namespace

int main() {
    categories();
    ordering();
    writeFailures();
    std::puts("Grid order PASS (legacy folders, storage groups, late USB, 700 entries, write faults and recovery)");
}
