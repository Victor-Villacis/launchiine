#pragma once

#include "StartupFile.h"

#include "fs/FileIO.h"
#include <cstdio>
#include <cstring>
#include <utility>

namespace StartupHealth {
    enum class Result { Waiting,
                        Cleared,
                        CleanupFailed };

    // Two distinct startup markers avoid a read/modify/write counter on FAT.
    // Never rename the running menu, change saved preferences or touch NAND.
    class Monitor {
    public:
        explicit Monitor(std::string root) : directory(std::move(root)) {}

        void begin() {
            if (started) return;
            started = true;
            // Read before creating any crash markers. The owner can leave
            // this file in place across boots, including on read-only media.
            if (matches(directory + "/safe-mode.txt", "launchiine safe v1\n")) {
                requested = recovery = true;
                return;
            }
            if (!FileIO::ensureDirectory(directory)) return;
            for (const auto *name : markers) {
                const auto path = directory + "/" + name;
                if (matches(path, token)) {
                    ++tracked;
                    continue;
                }
                const int fd = StartupFile::create(path.c_str());
                if (fd < 0) return;
                const auto count = write(fd, token, sizeof(token) - 1);
                if (close(fd) != 0 || count != sizeof(token) - 1) {
                    std::remove(path.c_str());
                    return;
                }
                ++tracked;
                return;
            }
            recovery = true;
        }

        // A successful scan may yield an empty library. Count an accessible
        // grid, even with no results, but never an open picker or dialog.
        Result observe(unsigned frames, bool canUseGrid, bool scanned) {
            if (!tracked || !canUseGrid || !scanned) return Result::Waiting;
            // Time spent behind the initial picker is not a grace period.
            if (!firstReadyFrame) firstReadyFrame = frames;
            if (frames - firstReadyFrame < 120) return Result::Waiting;
            return healthy();
        }

        // Retire only the markers seen or created by this boot. Never
        // retry from the render loop if the SD has become read-only.
        Result healthy(int (*erase)(const char *) = std::remove) {
            if (!tracked) return Result::Waiting;
            auto result = Result::Cleared;
            while (tracked) {
                const auto path = directory + "/" + markers[--tracked];
                if (!matches(path, token) || erase(path.c_str()) != 0) result = Result::CleanupFailed;
            }
            return result;
        }

        bool pending() const { return tracked; }
        bool recovering() const { return recovery; }
        bool manual() const { return requested; }

    private:
        static constexpr const char *markers[] = {"startup-1.pending", "startup-2.pending"};
        static constexpr char token[]          = "launchiine startup v1\n";
        template<size_t N>
        static bool matches(const std::string &path, const char (&expected)[N]) {
            FILE *file = fopen(path.c_str(), "rb");
            if (!file) return false;
            char data[N];
            const size_t count = fread(data, 1, sizeof(data), file);
            const bool valid   = !ferror(file) && count == N - 1 && !memcmp(data, expected, count);
            return fclose(file) == 0 && valid;
        }

        std::string directory;
        unsigned firstReadyFrame = 0;
        unsigned tracked         = 0;
        bool started = false, recovery = false, requested = false;
    };

    inline Monitor &session() {
        static Monitor current("fs:/vol/external01/wiiu/launchiine");
        return current;
    }
} // namespace StartupHealth
