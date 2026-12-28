#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace AromaPlugins {
    struct Plugin {
        std::string name, version, author, description;
    };

    struct Status {
        // Unknown and a confirmed empty plugin list are distinct.
        std::optional<uint32_t> loaded;
        std::optional<bool> reload;
        std::vector<Plugin> entries;
    };

    struct Files {
        bool readable = false, truncated = false;
        std::vector<std::string> names;
    };

    // On demand only. WUPS identifies plugins by handles, never by filename.
    Status status();
    Files files();
} // namespace AromaPlugins
