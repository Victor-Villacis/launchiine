#pragma once

#include <map>
#include <stdint.h>
#include <string>

//! forward declaration
class GuiImageData;

class Resources {
public:
    static void Clear();

    static bool HasFile(const char *filename);

    static const uint8_t *GetFile(const char *filename);

    static uint32_t GetFileSize(const char *filename);

    static GuiImageData *GetImageData(const char *filename);

    static void RemoveImageData(GuiImageData *image);

private:
#ifdef LAUNCHIINE_CEMU_STRESS
    friend class CemuStress;
#endif
    static Resources *instance;

    Resources() {}

    ~Resources() {}

    std::map<std::string, std::pair<uint32_t, GuiImageData *>> imageDataMap;
};