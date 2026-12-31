#include "fs/FSUtils.h"
#include "fs/FileIO.h"
#include "utils/logger.h"
#include <algorithm>
#include <coreinit/filesystem.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int32_t FSUtils::LoadFileToMem(const char *filepath, uint8_t **inbuffer, uint32_t *size, uint32_t maxBytes) {
    //! Always initialize outputs on failure.
    *inbuffer = nullptr;
    if (size)
        *size = 0;

    int32_t iFd = open(filepath, O_RDONLY);
    if (iFd < 0)
        return -1;

    off_t end = lseek(iFd, 0, SEEK_END);
    if (end <= 0 || static_cast<uint64_t>(end) > std::min(maxBytes, MAX_FILE_BYTES) || lseek(iFd, 0, SEEK_SET) != 0) {
        close(iFd);
        return -2;
    }
    uint32_t filesize = (uint32_t) end;

    //! The FS reads straight into an aligned buffer by DMA in 0x40 byte units, so the last
    //! read can write up to 63 bytes past the requested size. A buffer of the exact file
    //! size let that overwrite the neighbouring allocation (seen as corrupted icon
    //! textures). Align start and size to 0x40.
    uint32_t allocSize = (filesize + 0x3F) & ~0x3F;
    uint8_t *buffer    = (uint8_t *) memalign(0x40, allocSize > 0 ? allocSize : 0x40);
    if (buffer == nullptr) {
        close(iFd);
        return -2;
    }

    //! large reads: every read is a round trip to the file system (a 600 KB cover took ~40)
    uint32_t blocksize = 0x100000;
    uint32_t done      = 0;
    int32_t readBytes  = 0;

    while (done < filesize) {
        if (done + blocksize > filesize) {
            blocksize = filesize - done;
        }
        readBytes = read(iFd, buffer + done, blocksize);
        if (readBytes <= 0)
            break;
        done += readBytes;
    }

    close(iFd);

    if (done != filesize) {
        free(buffer);
        buffer = nullptr;
        return -3;
    }

    *inbuffer = buffer;

    //! sign is optional input
    if (size) {
        *size = filesize;
    }

    return filesize;
}

int32_t FSUtils::CreateSubfolder(const char *path) {
    return path && FileIO::ensureDirectory(path);
}

int32_t FSUtils::saveBufferToFile(const char *path, const void *buffer, uint32_t size) {
    auto result = FileIO::save(path, buffer, size);
    if (result < 0) {
        DEBUG_FUNCTION_LINE("Failed to write %s", path ? path : "(null)");
    }
    return result;
}

bool FSUtils::LoadFileRawFS(const char *path, std::vector<uint8_t> &out, bool *mediaFailure) {
    bool failedMedia = false;
    const auto track = [&failedMedia](FSStatus status) {
        if (status == FS_STATUS_MEDIA_ERROR || status == FS_STATUS_MEDIA_NOT_READY) {
            failedMedia = true;
        }
        return status;
    };
    out.clear();
    auto *client             = (FSClient *) memalign(0x40, sizeof(FSClient));
    auto *block              = (FSCmdBlock *) memalign(0x40, sizeof(FSCmdBlock));
    constexpr uint32_t CHUNK = 0x4000;
    auto *chunk              = (uint8_t *) memalign(0x40, CHUNK);
    bool result              = false;
    if (client && block && chunk) {
        FSInit();
        if (FSAddClient(client, FS_ERROR_FLAG_ALL) == FS_STATUS_OK) {
            FSInitCmdBlock(block);
            FSFileHandle handle = 0;
            if (track(FSOpenFile(client, block, path, "r", &handle, FS_ERROR_FLAG_ALL)) == FS_STATUS_OK) {
                result = true;
                while (true) {
                    FSStatus read = track(FSReadFile(client, block, chunk, 1, CHUNK, handle, 0, FS_ERROR_FLAG_ALL));
                    if (read < 0) {
                        result = false;
                        break;
                    }
                    if (read == 0) {
                        break;
                    }
                    out.insert(out.end(), chunk, chunk + read);
                    if (out.size() > 16 * 1024 * 1024) { // no icon or splash is that big
                        result = false;
                        break;
                    }
                }
                track(FSCloseFile(client, block, handle, FS_ERROR_FLAG_ALL));
            }
            FSDelClient(client, FS_ERROR_FLAG_ALL);
        }
    }
    free(chunk);
    free(block);
    free(client);
    if (mediaFailure) *mediaFailure = failedMedia;
    if (!result || failedMedia) out.clear();
    return result && !failedMedia;
}
