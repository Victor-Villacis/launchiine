#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Render-thread preferences. A folder ID of zero denotes the main grid.
// Failed writes leave the current view and the prior saved layout intact.
namespace GridOrder {
    bool automatic();
    bool setAutomatic(bool enabled);

    bool hasCustom(uint64_t folder);
    bool reset(uint64_t folder);
    bool move(uint64_t folder, const std::vector<uint64_t> &visible, uint64_t id, size_t targetIndex);

    // Apply to the compact, alphabetical contents of a single folder.
    // Search is always library-wide and never changes the saved order.
    void apply(uint64_t folder, std::vector<uint64_t> &visible);

    // Avoid giving a newly-created folder the saved positions of a deleted one.
    bool references(uint64_t folder);
} // namespace GridOrder
