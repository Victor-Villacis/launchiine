#ifndef __FS_UTILS_H_
#define __FS_UTILS_H_

#include "FileIO.h"
#include <vector>
#include <wut_types.h>

class FSUtils {
    static constexpr uint32_t MAX_FILE_BYTES = 64 * 1024 * 1024;

public:
    // A caller can lower the 64 MiB ceiling before the DMA buffer is allocated.
    static int32_t LoadFileToMem(const char *filepath, uint8_t **inbuffer, uint32_t *size, uint32_t maxBytes = MAX_FILE_BYTES);

    static int32_t CreateSubfolder(const char *fullpath);

    template<class Produce>
    static bool saveChunks(const char *path, Produce produce) {
        return FileIO::saveChunks(path, produce);
    }

    static int32_t saveBufferToFile(const char *path, const void *buffer, uint32_t size);

    //! Reads a whole file through FSOpenFile/FSReadFile only (no stat, no seek). Needed for
    //! the virtual files of homebrew titles, which the Aroma homebrew_on_menu plugin serves
    //! by hooking exactly those calls. path is an FS path like "/vol/storage_mlc01/...".
    //! Only explicit media errors set mediaFailure. A missing file is an ordinary failure.
    static bool LoadFileRawFS(const char *path, std::vector<uint8_t> &out, bool *mediaFailure = nullptr);
};

#endif // __FS_UTILS_H_
