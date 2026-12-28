#pragma once
#include "ResidentCast.h"
#include "ResidentPack.h"
#include "fs/FSUtils.h"
#include <chrono>
#include <future>

namespace Plaza {
    // One job per menu session. The worker neither captures a UI pointer
    // nor touches GX2. A pending future joins when the owner goes away.
    class ResidentLoader {
    public:
        PackStatus status() const { return state; }
        void poll() {
            try {
                if (state == PackStatus::Unused) {
                    task  = std::async(std::launch::async, [] {
                        uint8_t *data = nullptr;
                        uint32_t size = 0;
                        const auto n  = FSUtils::LoadFileToMem(ResidentPack::PATH, &data, &size, ResidentPack::LIMIT);
                        return ResidentPack::take(data, n > 0 && uint32_t(n) == size ? size : 0);
                     });
                    state = PackStatus::Loading;
                } else if (state == PackStatus::Loading && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    pack  = task.get();
                    state = pack.count ? PackStatus::Ready : PackStatus::Unavailable;
                }
            } catch (...) {
                state = PackStatus::Unavailable;
            }
        }
        const ResidentPack &get() const { return pack; }
        void releaseBytes() { pack.bytes.reset(); }

    private:
        std::future<ResidentPack> task;
        ResidentPack pack;
        PackStatus state = PackStatus::Unused;
    };
} // namespace Plaza
