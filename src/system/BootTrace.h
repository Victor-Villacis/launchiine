#pragma once

#include "StartupFile.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <unistd.h>

namespace BootTrace {
    // Main thread only. Close each milestone immediately so the last completed
    // phase can survive a freeze. Never rotate or truncate an existing file.
    class Trace {
    public:
        explicit Trace(const std::string &root) : marker(root + "/diagnostics.txt"), log(root + "/boot-trace.txt") {}

        bool requestedForSession() const { return enabled; }

        void begin() {
            enabled = false;
            if (!requested()) return;
            const int fd = open(log.c_str(), O_RDWR);
            if (fd < 0) {
                if (errno != ENOENT) return;
                const int fresh = StartupFile::create(log.c_str());
                if (fresh < 0) return;
                const bool written = write(fresh, header, sizeof(header) - 1) == sizeof(header) - 1;
                enabled            = close(fresh) == 0 && written;
                return;
            }
            const bool written = append(fd, "boot\n", 5, true);
            enabled            = close(fd) == 0 && written;
        }

        template<size_t N>
        void mark(const char (&phase)[N]) {
            if (!enabled || N < 2 || N > 49 || phase[N - 1] != '\0') return;
            char line[49];
            for (size_t i = 0; i < N - 1; ++i) {
                const char c = phase[i];
                if (c == '-') {
                    if (i == 0 || i == N - 2 || phase[i - 1] == '-') return;
                } else if (c < 'a' || c > 'z') {
                    return;
                }
                line[i] = c;
            }
            if (N == 5 && !memcmp(line, "boot", 4)) return;
            line[N - 1]  = '\n';
            const int fd = open(log.c_str(), O_RDWR);
            if (fd < 0) {
                enabled = false;
                return;
            }
            const bool written = append(fd, line, N, false);
            enabled            = close(fd) == 0 && written;
        }

    private:
        static constexpr char header[] = "launchiine trace v1\nboot\n";
        static constexpr size_t limit  = 8192;

        bool requested() const {
            constexpr char token[] = "launchiine diagnostics v1\n";
            FILE *file             = fopen(marker.c_str(), "rb");
            if (!file) return false;
            alignas(0x40) char data[0x40];
            const size_t count = fread(data, 1, sizeof(token), file);
            const bool valid   = !ferror(file) && feof(file) && count == sizeof(token) - 1 && !memcmp(data, token, count);
            return fclose(file) == 0 && valid;
        }

        static bool append(int fd, const char *line, size_t size, bool starting) {
            // Check ownership on the same descriptor used for the write. A
            // missing or partially written header is never safe to adopt.
            // Pad raw reads to a full Wii U filesystem DMA block.
            alignas(0x40) char data[0x40];
            constexpr size_t headerBytes = sizeof(header) - 1;
            if (read(fd, data, headerBytes) != headerBytes || memcmp(data, header, headerBytes)) return false;
            const auto end = lseek(fd, 0, SEEK_END);
            if (end < static_cast<off_t>(headerBytes) || end > static_cast<off_t>(limit - size)) return false;
            if (starting) {
                if (lseek(fd, end - 1, SEEK_SET) != end - 1 || read(fd, data, 1) != 1) return false;
                // Keep a torn phase distinguishable from a complete one.
                if (data[0] != '\n') {
                    constexpr char resumed[] = " [incomplete]\nboot\n";
                    if (static_cast<size_t>(end) > limit - (sizeof(resumed) - 1)) return false;
                    return write(fd, resumed, sizeof(resumed) - 1) == sizeof(resumed) - 1;
                }
            }
            return write(fd, line, size) == static_cast<ssize_t>(size);
        }

        std::string marker, log;
        bool enabled = false;
    };

    inline Trace &session() {
        static Trace current("fs:/vol/external01/wiiu/launchiine");
        return current;
    }
} // namespace BootTrace
