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
    // Returns true when the title-to-catalog keys were rebuilt.
    bool sync(GameList &list, bool force = false);
    std::string keyFor(uint64_t titleId) const;
    // A late duplicate product can change a key without moving any icon.
    uint32_t keyRevision() const { return revision; }
    size_t matched() const;
    size_t size() const {
        return keys.size();
    }

    void setDisplayOrder(std::vector<uint64_t> titles);
    // Slot in the same compact layout supplied to setDisplayOrder.
    void prefetch(int32_t slot);
    const std::vector<uint64_t> &displayOrder() const { return order; }

private:
    std::map<uint64_t, std::string> keys;
    uint32_t revision      = 0;
    size_t readyCount      = 0;
    uint32_t nameRevision  = 0;
    uint32_t changedFrames = 0;
    std::vector<uint64_t> order;
    int32_t prefetchedPage = -1;
};
