/****************************************************************************
 * Copyright (C) 2015 Dimok
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#pragma once

#include <coreinit/thread.h>
#include <cstdlib>
#include <malloc.h>
#include <memory>

namespace RenderThread {
    // Keep GX2 pinned to core 1. The caller outlives this joinable thread.
    inline bool run(OSThreadEntryPointFn entry, void *context) {
        constexpr uint32_t stackSize = 0x800000;
        // Preserve the original GX2 thread flags. The pinned bit has no name in this WUT.
        constexpr OSThreadAttributes pinned     = 0x10;
        constexpr OSThreadAttributes attributes = OS_THREAD_ATTRIB_AFFINITY_CPU1 | pinned;
        using Buffer                            = std::unique_ptr<void, decltype(&std::free)>;
        Buffer threadMemory(memalign(8, sizeof(OSThread)), std::free);
        Buffer stack(memalign(0x20, stackSize), std::free);
        auto *thread = static_cast<OSThread *>(threadMemory.get());
        if (!thread || !stack || !OSCreateThread(thread, entry, 1, static_cast<char *>(context), static_cast<char *>(stack.get()) + stackSize, stackSize, 0, attributes)) {
            return false;
        }
        OSResumeThread(thread);
        return OSJoinThread(thread, nullptr);
    }
} // namespace RenderThread
