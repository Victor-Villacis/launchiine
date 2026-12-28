#pragma once

#include <map>
#include <stdint.h>
#include <string>

//! forward declaration
class GuiImageData;

class GuiSound;

class Resources {
public:
    static void Clear();

    static bool HasFile(const char *filename);

    static const uint8_t *GetFile(const char *filename);

    static uint32_t GetFileSize(const char *filename);

    static GuiImageData *GetImageData(const char *filename);

    static void RemoveImageData(GuiImageData *image);

    static GuiSound *GetSound(const char *filename);

    static void RemoveSound(GuiSound *sound);

private:
#ifdef LAUNCHIINE_CEMU_STRESS
    friend class CemuStress;
#endif
    static Resources *instance;

    Resources() {}

    ~Resources() {}

    std::map<std::string, std::pair<uint32_t, GuiImageData *>> imageDataMap;
    std::map<std::string, std::pair<uint32_t, GuiSound *>> soundDataMap;
};