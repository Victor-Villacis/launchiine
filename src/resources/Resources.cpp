#include "Resources.h"
#include "filelist.h"
#include "game/Theme.h"
#include "utils/AsyncExecutor.h"
#include <gui/GuiImageData.h>
#include <gui/GuiSound.h>
#include <strings.h>

namespace {
    const ResourceFile *findFile(const char *name) {
        for (const auto &file : resources) {
            if (strcasecmp(name, file.name) == 0) return &file;
        }
        return nullptr;
    }

    template<class T>
    T *acquire(std::map<std::string, std::pair<uint32_t, T *>> &cache, const std::string &name) {
        auto it = cache.find(name);
        if (it != cache.end()) {
            ++it->second.first;
            return it->second.second;
        }
        auto *file = findFile(name.c_str());
        if (!file) return nullptr;
        auto *item = new T(file->data, file->size);
        cache.emplace(name, std::make_pair(1u, item));
        return item;
    }

    template<class T>
    void release(std::map<std::string, std::pair<uint32_t, T *>> &cache, T *item) {
        for (auto it = cache.begin(); it != cache.end(); ++it) {
            if (it->second.second != item) continue;
            if (--it->second.first == 0) {
                AsyncExecutor::pushForDelete(item);
                cache.erase(it);
            }
            return;
        }
    }
} // namespace

Resources *Resources::instance = nullptr;

void Resources::Clear() {
    delete instance;
    instance = nullptr;
}

bool Resources::HasFile(const char *name) {
    return name && findFile(name);
}

const uint8_t *Resources::GetFile(const char *name) {
    auto *file = findFile(Theme::resourceName(name).c_str());
    return file ? file->data : nullptr;
}

uint32_t Resources::GetFileSize(const char *name) {
    auto *file = findFile(Theme::resourceName(name).c_str());
    return file ? file->size : 0;
}

GuiImageData *Resources::GetImageData(const char *name) {
    if (!instance) instance = new Resources;
    return acquire(instance->imageDataMap, Theme::resourceName(name));
}

void Resources::RemoveImageData(GuiImageData *image) {
    if (instance && image) release(instance->imageDataMap, image);
}

GuiSound *Resources::GetSound(const char *name) {
    if (!instance) instance = new Resources;
    return acquire(instance->soundDataMap, name);
}

void Resources::RemoveSound(GuiSound *sound) {
    if (instance && sound) release(instance->soundDataMap, sound);
}
