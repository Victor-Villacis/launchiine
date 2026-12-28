#pragma once

#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace FileIO {
    // Startup, artwork and patch workers can create this directory together.
    // An existing regular file is never a successful directory creation.
    inline bool ensureDirectory(std::string path) {
        while (path.size() > 1 && path.back() == '/') path.pop_back();
        if (path.empty()) return false;
        struct stat entry {};
        if (stat(path.c_str(), &entry) == 0) return S_ISDIR(entry.st_mode);
        if (errno != ENOENT || path == "/") return false;
        const auto slash = path.rfind('/');
        if (slash != path.npos && slash > 0 && !ensureDirectory(path.substr(0, slash))) return false;
        if (mkdir(path.c_str(), 0777) == 0) return true;
        return errno == EEXIST && stat(path.c_str(), &entry) == 0 && S_ISDIR(entry.st_mode);
    }

    // Stream the optional icon cache through a bounded buffer. Always close
    // the descriptor, including on a short write or failed producer.
    template<class Produce>
    bool saveChunks(const char *path, Produce produce) {
        if (!path) return false;
        const int fd = open(path, O_WRONLY | O_TRUNC | O_CREAT, 0666);
        if (fd < 0) return false;
        const bool complete = produce([fd](const void *buffer, uint32_t size) {
            uint32_t done = 0;
            while (done < size) {
                const auto bytes = write(fd, static_cast<const uint8_t *>(buffer) + done, size - done);
                if (bytes < 0 && errno == EINTR) continue;
                if (bytes <= 0) return false;
                done += bytes;
            }
            return true;
        });
        return close(fd) == 0 && complete;
    }

    inline int32_t save(const char *path, const void *buffer, uint32_t size) {
        if ((!buffer && size) || size > INT32_MAX) return -1;
        const bool ok = saveChunks(path, [&](auto writeChunk) { return writeChunk(buffer, size); });
        return ok ? static_cast<int32_t>(size) : -1;
    }
} // namespace FileIO
