#pragma once

#include "fs/FileIO.h"
#include <cstdio>
#include <cstring>
#include <utility>

namespace StartupHealth {
    // Two distinct create-only markers avoid a read/modify/write counter on FAT.
    // Never rename the running menu, change saved preferences or touch NAND.
    class Monitor {
    public:
        explicit Monitor(std::string root) : directory(std::move(root)) {}

        void begin() {
            if (!FileIO::ensureDirectory(directory)) return;
            for (const auto *name : {"startup-1.pending", "startup-2.pending"}) {
                const auto path = directory + "/" + name;
                if (ours(path)) {
                    tracked = true;
                    continue;
                }
                const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
                if (fd < 0) return;
                const auto count = write(fd, token, sizeof(token) - 1);
                if (close(fd) != 0 || count != sizeof(token) - 1) {
                    std::remove(path.c_str());
                    return;
                }
                tracked = true;
                return;
            }
            recovery = tracked = true;
        }

        void healthy() {
            if (!tracked) return;
            for (const auto *name : {"startup-2.pending", "startup-1.pending"}) {
                const auto path = directory + "/" + name;
                if (ours(path)) std::remove(path.c_str());
            }
            tracked = false;
        }

        bool pending() const { return tracked; }
        bool recovering() const { return recovery; }

    private:
        static constexpr char token[] = "launchiine startup v1\n";
        static bool ours(const std::string &path) {
            FILE *file = fopen(path.c_str(), "rb");
            if (!file) return false;
            char data[sizeof(token)];
            const size_t count = fread(data, 1, sizeof(data), file);
            const bool valid   = !ferror(file) && count == sizeof(token) - 1 && !memcmp(data, token, count);
            return fclose(file) == 0 && valid;
        }

        std::string directory;
        bool tracked = false, recovery = false;
    };

    inline Monitor &session() {
        static Monitor current("fs:/vol/external01/wiiu/launchiine");
        return current;
    }
} // namespace StartupHealth
