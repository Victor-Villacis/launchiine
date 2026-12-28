#include "MenuAudio.h"
#include "utils/logger.h"
#include <atomic>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <gui/sounds/SoundHandler.hpp>
#include <sndcore2/core.h>

extern "C" AXResult __real_AXRegisterAppFrameCallback(AXFrameCallback callback);

namespace {
    // libgui 20220109 registers its callback from the worker while the
    // constructor is still waiting for that worker. The callback dereferences
    // handlerInstance, which instance() publishes only AFTER construction.
    constexpr uint32_t READY  = 1;
    constexpr uint32_t MIXING = 2;
    std::atomic<uint32_t> state{0};
    std::atomic<bool> mixed{false};
    std::atomic<AXResult> registration{-1};

    // Access the protected callback without changing libgui or its ABI.
    struct GuardedHandler : private SoundHandler {
        static bool owns(AXFrameCallback callback) {
            return callback == axFrameCallback;
        }

        static void frame() {
            uint32_t idle = READY;
            if (!state.compare_exchange_strong(idle, READY | MIXING, std::memory_order_acquire)) return;
            axFrameCallback();
            if (!mixed.load(std::memory_order_relaxed)) mixed.store(true, std::memory_order_relaxed);
            state.fetch_and(~MIXING, std::memory_order_release);
        }
    };
} // namespace

// The linker wraps only this RPX's imports. Keep unrelated AX users intact.
extern "C" AXResult __wrap_AXRegisterAppFrameCallback(AXFrameCallback callback) {
    if (!GuardedHandler::owns(callback)) return __real_AXRegisterAppFrameCallback(callback);
    const auto result = __real_AXRegisterAppFrameCallback(GuardedHandler::frame);
    registration.store(result, std::memory_order_release);
    return result;
}

namespace MenuAudio {
    bool start() {
        if (state.load(std::memory_order_relaxed) & READY) return true;
        SoundHandler::instance();
        const auto result = registration.load(std::memory_order_acquire);
        if (result != AX_RESULT_SUCCESS) {
            DEBUG_FUNCTION_LINE("Audio callback unavailable (%d), continuing without menu sound", (int) result);
            return false;
        }
        state.store(READY, std::memory_order_release);
        return true;
    }

    void reportActivity() {
        // Never log, allocate or wait on the mixer thread.
        static bool reported = false;
        if (!reported && mixed.load(std::memory_order_relaxed)) {
            DEBUG_FUNCTION_LINE("Audio callback active");
            reported = true;
        }
    }

    void shutdown() {
        if (state.fetch_and(~READY, std::memory_order_acq_rel) & READY) {
            const auto result = AXDeregisterAppFrameCallback(GuardedHandler::frame);
            if (result != AX_RESULT_SUCCESS) DEBUG_FUNCTION_LINE("Audio callback removal failed (%d)", (int) result);
            // An AX frame can already be inside libgui. Keep its handler alive
            // if it stalls rather than freeing it underneath the mixer.
            for (unsigned i = 0; state.load(std::memory_order_acquire) & MIXING; ++i) {
                if (i == 100) {
                    DEBUG_FUNCTION_LINE("Audio frame still running at exit, retaining sound handler");
                    return;
                }
                OSSleepTicks(OSMillisecondsToTicks(1));
            }
        }
        SoundHandler::DestroyInstance();
    }
} // namespace MenuAudio
