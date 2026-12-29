#pragma once

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace StartupFile {
    // The pinned Wii U runtime accepts only exact fopen-equivalent modes.
    // "a" creates an absent file without truncating an existing one. Refuse
    // even empty existing files and recheck size on the opened descriptor.
    // The Wii U path assumes one writer. Keep O_EXCL on hosts that support it.
    inline int create(const char *path) {
        struct stat entry {};
        if (stat(path, &entry) == 0 || errno != ENOENT) return -1;
        int flags = O_WRONLY | O_CREAT | O_APPEND;
#ifndef __WIIU__
        flags |= O_EXCL;
#endif
        int fd = open(path, flags, 0666);
        if (fd < 0) return -1;
        if (fstat(fd, &entry) == 0 && entry.st_size == 0) return fd;
        close(fd);
        return -1;
    }
} // namespace StartupFile
