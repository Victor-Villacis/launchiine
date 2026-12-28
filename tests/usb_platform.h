// Read-only device enumeration fixture. The layout matches coreinit/mcp.h.
#pragma once

#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

struct __attribute__((packed)) MCPDevice {
    char type[8];
    char reserved[128];
    char filesystem[8];
    char path[0x27F];
    uint32_t flags, uid, index;
};
static_assert(sizeof(MCPDevice) == 0x31B);

namespace sim {
    inline std::vector<MCPDevice> devices;
    inline int deviceError = 0;
    inline int deviceCalls = 0;
} // namespace sim

inline int32_t MCP_DeviceList(int, int *count, MCPDevice *out, uint32_t bytes) {
    ++sim::deviceCalls;
    assert(count && out && ((uintptr_t) out % 0x40) == 0);
    if (sim::deviceError) return sim::deviceError;
    for (size_t i = 0; i < sim::devices.size() && i < bytes / sizeof(MCPDevice); ++i) {
        out[i] = sim::devices[i];
    }
    *count = (int) sim::devices.size();
    return 0;
}
