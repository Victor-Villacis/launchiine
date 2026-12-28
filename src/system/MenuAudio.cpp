#include "MenuAudio.h"
#include "utils/logger.h"
#include <atomic>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <gui/sounds/SoundHandler.hpp>
#include <sndcore2/core.h>

extern "C" AXResult __real_AXRegisterAppFrameCallback(AXFrameCallback callback);
extern "C" void __real_AXQuit();

namespace {
    // libgui 20220109 registers its callback from the worker while the
    // constructor is still waiting for that worker. The callback dereferences
    // handlerInstance, which instance() publishes only AFTER construction.
    constexpr uint32_t READY  = 1;
    constexpr uint32_t MIXING = 2;
    std::atomic<uint32_t> state{0};
    std::atomic<bool> mixed{false};
    std::atomic<AXResult> registration{-1};
    std::atomic<void *> exitingWorker{nullptr};
    std::atomic<bool> quitRequested{false};

    // Access the protected callback without changing libgui or its ABI.
    struct GuardedHandler : private SoundHandler {
        static bool owns(AXFrameCallback callback) {
            return callback == axFrameCallback;
        }

        static void *worker() {
            return handlerInstance ? handlerInstance->getThread() : nullptr;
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

// libgui 20220109 calls AXQuit before deleting its voices. AXQuit resets the
// voice pool, so defer just this worker's request until it has freed them.
extern "C" void __wrap_AXQuit() {
    auto *worker = exitingWorker.load(std::memory_order_acquire);
    if (worker && worker == OSGetCurrentThread()) {
        quitRequested.store(true, std::memory_order_release);
        return;
    }
    __real_AXQuit();
}

namespace MenuAudio {
    bool start() {
        const auto status = state.load(std::memory_order_acquire);
        if (status & READY) return true;
        // A timed-out shutdown still owns the decoder until MIXING clears.
        if (status & MIXING) return false;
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

    void shutdown(const std::function<void()> &releaseSounds) {
        if (state.fetch_and(~READY, std::memory_order_acq_rel) & READY) {
            const auto result = AXDeregisterAppFrameCallback(GuardedHandler::frame);
            if (result != AX_RESULT_SUCCESS) DEBUG_FUNCTION_LINE("Audio callback removal failed (%d)", (int) result);
        }
        // GuiSound's destructor removes its decoder from SoundHandler. AX
        // can still be using that decoder after deregistration or a timeout.
        for (unsigned i = 0; state.load(std::memory_order_acquire) & MIXING; ++i) {
            if (i == 100) {
                DEBUG_FUNCTION_LINE("Audio frame still running at exit, retaining sounds and handler");
                return;
            }
            OSSleepTicks(OSMillisecondsToTicks(1));
        }
        if (releaseSounds) releaseSounds();
        exitingWorker.store(GuardedHandler::worker(), std::memory_order_release);
        // The base CThread destructor joins the non-detached sound worker.
        SoundHandler::DestroyInstance();
        exitingWorker.store(nullptr, std::memory_order_release);
        if (quitRequested.exchange(false, std::memory_order_acq_rel)) __real_AXQuit();
    }
} // namespace MenuAudio
