#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

class GameList;

// Render-thread link between installed titles and GameTDB. A title ID is
// stable for this session. Its catalog key can change as USB titles arrive.
class TitleCatalog {
public:
    static bool eligible(uint64_t titleId) {
        const auto type = titleId >> 32;
        return type == 0x00050000 || type == 0x00050002; // games and demos
    }

    void sync(GameList &list, bool force = false);
    std::string keyFor(uint64_t titleId) const;
    size_t matched() const;
    size_t size() const {
        return keys.size();
    }

    void setDisplayOrder(std::vector<uint64_t> titles);
    void prefetch(uint64_t selection);

private:
    std::map<uint64_t, std::string> keys;
    size_t readyCount      = 0;
    uint32_t nameRevision  = 0;
    uint32_t changedFrames = 0;
    std::vector<uint64_t> order;
    uint64_t lastSelection = 0;
    int32_t prefetchedPage = -1;
};
