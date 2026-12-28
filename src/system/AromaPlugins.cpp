#include "AromaPlugins.h"
#include "menu/SearchInput.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <coreinit/dynload.h>
#include <dirent.h>
#include <string_view>
#include <utility>

namespace AromaPlugins {
    namespace {
        constexpr uint32_t LIMIT        = 128;
        constexpr const char *DIRECTORY = "fs:/vol/external01/wiiu/environments/aroma/plugins";

        // Read-only subset of wiiu-env/libwupsbackend, import_defines.h.
        // Gate both API and record versions before requesting metadata.
        struct MetadataV2 {
            uint32_t format;
            char name[256], author[256], timestamp[256], description[256], license[256], version[256], storageId[256];
            uint32_t size;
        };
        static_assert(sizeof(MetadataV2) == 1800);

        struct Backend {
            OSDynLoad_Module handle  = nullptr;
            Backend(const Backend &) = delete;
            Backend &operator=(const Backend &) = delete;

            Backend() {
                OSDynLoad_Module acquired = nullptr;
                if (OSDynLoad_Acquire("homebrew_wupsbackend", &acquired) == OS_DYNLOAD_OK) handle = acquired;
            }
            ~Backend() {
                if (handle) OSDynLoad_Release(handle);
            }
            template<typename T>
            T find(const char *name) const {
                void *address = nullptr;
                if (!handle || OSDynLoad_FindExport(handle, false, name, &address) != OS_DYNLOAD_OK) return nullptr;
                return reinterpret_cast<T>(address);
            }
        };

        // Backend fields are bounded byte arrays. Keep each label to one
        // display line even with malformed, truncated or multilingual text.
        std::string label(std::string_view text) {
            std::string result;
            while (!text.empty() && text.front()) {
                const auto original = text;
                const auto cp       = SearchInput::nextCodePoint(text);
                if (cp < 32 || (cp >= 127 && cp < 160) || cp == 0x2028 || cp == 0x2029) result += ' ';
                else if (cp == 0xFFFD)
                    result += '?';
                else
                    result += original.substr(0, original.size() - text.size());
            }
            return result;
        }

        template<size_t N>
        std::string field(const char (&source)[N]) {
            return label(std::string_view(source, N));
        }
    } // namespace

    Status status() {
        Status result;
        Backend api;
        using Query        = uint32_t (*)(uint32_t *);
        const auto version = api.find<Query>("WUPSGetAPIVersion");
        uint32_t level     = 0;
        if (!version || version(&level) || (level != 2 && level != 3)) return result;

        const auto pending = api.find<uint32_t (*)(bool *)>("WUPSWillReloadPluginsOnNextLaunch");
        bool reload        = false;
        if (pending && !pending(&reload)) result.reload = reload;

        const auto count = api.find<Query>("WUPSGetNumberOfLoadedPlugins");
        uint32_t total   = 0;
        if (!count || count(&total)) return result;
        result.loaded = total;
        if (!total) return result;

        using GetHandles = uint32_t (*)(uint32_t *, uint32_t, uint32_t *, uint32_t *);
        using GetInfo    = uint32_t (*)(const uint32_t *, MetadataV2 *, uint32_t);
        const auto list  = api.find<GetHandles>("WUPSGetLoadedPlugins");
        const auto read  = api.find<GetInfo>("WUPSGetMetaInformation");
        if (!list || !read) return result;
        std::array<uint32_t, LIMIT> handles{};
        const auto needed = std::min(total, LIMIT);
        uint32_t returned = 0, format = 0;
        if (list(handles.data(), needed, &returned, &format) || returned != needed || format != 2) return result;
        // Request one record at a time to keep the render stack bounded.
        result.entries.reserve(needed);
        for (uint32_t i = 0; i < needed; ++i) {
            MetadataV2 data{};
            if (!handles[i] || read(&handles[i], &data, 1) || data.format != 2) continue;
            auto name = field(data.name);
            if (name.find_first_not_of(' ') == name.npos) continue;
            result.entries.push_back({std::move(name), field(data.version), field(data.author), field(data.description)});
        }
        std::sort(result.entries.begin(), result.entries.end(), [](const auto &a, const auto &b) { return a.name < b.name; });
        return result;
    }

    Files files() {
        Files result;
        auto *dir = opendir(DIRECTORY);
        if (!dir) return result;
        result.readable = true;
        for (;;) {
            errno             = 0;
            const auto *entry = readdir(dir);
            if (!entry) {
                if (errno) result.readable = false;
                break;
            }
            const std::string_view name(entry->d_name);
            if (entry->d_type == DT_DIR || name.size() <= 4 || name.front() == '.' || name.substr(name.size() - 4) != ".wps") continue;
            if (result.names.size() == LIMIT) {
                result.truncated = true;
                break;
            }
            result.names.push_back(label(name));
        }
        closedir(dir);
        std::sort(result.names.begin(), result.names.end());
        return result;
    }
} // namespace AromaPlugins
