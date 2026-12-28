// Reproduce libgui's registration from inside the constructor. A real AX
// frame can run before SoundHandler::instance() assigns the singleton.
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>

using AXResult = int32_t;
using AXFrameCallback = void (*)();
constexpr AXResult AX_RESULT_SUCCESS = 0;
extern "C" AXResult __wrap_AXRegisterAppFrameCallback(AXFrameCallback);

static AXFrameCallback mixer;
static bool published, fail;
static std::atomic<bool> holdFrame{false}, inFrame{false};
static unsigned sleeps;
static unsigned OSMillisecondsToTicks(unsigned ms) { return ms; }
static void OSSleepTicks(unsigned ticks) {
    assert(ticks == 1 && published);
    ++sleeps;
    holdFrame.store(false);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

static unsigned frames, registrations, activeLogs, failures, removals;

static void DEBUG_FUNCTION_LINE(const char *message, ...) {
    if (strstr(message, "Audio callback active")) ++activeLogs;
    if (strstr(message, "unavailable")) ++failures;
}

static void unrelated() {}

extern "C" AXResult __real_AXRegisterAppFrameCallback(AXFrameCallback callback) {
    if (callback == unrelated) return 123;
    ++registrations;
    assert(!published);
    if (fail) return -13;
    mixer = callback;
    mixer(); // Must not run the original callback yet.
    return AX_RESULT_SUCCESS;
}

static AXResult AXDeregisterAppFrameCallback(AXFrameCallback callback) {
    assert(mixer == callback && published);
    ++removals;
    callback(); // Late callback after closing the gate.
    return inFrame.load() ? -1 : AX_RESULT_SUCCESS;
}

struct SoundHandler {
    static void instance() {
        if (published) return;
        std::thread worker([] {
            auto result = __wrap_AXRegisterAppFrameCallback(axFrameCallback);
            assert(result == (fail ? -13 : 0));
        });
        worker.join();
        published = true;
    }
    static void DestroyInstance() {
        assert(!inFrame.load());
        published = false;
    }

protected:
    static void axFrameCallback() {
        assert(published);
        ++frames;
        inFrame.store(true);
        while (holdFrame.load()) std::this_thread::yield();
        inFrame.store(false);
    }
};

#include "system/MenuAudio.cpp"

int main() {
    assert(__wrap_AXRegisterAppFrameCallback(unrelated) == 123);
    MenuAudio::reportActivity();
    MenuAudio::shutdown();
    assert(!registrations && !activeLogs && !removals);

    fail = true;
    assert(!MenuAudio::start());
    MenuAudio::shutdown();
    assert(failures == 1 && !mixer && !removals);

    fail = false;
    assert(MenuAudio::start() && MenuAudio::start());
    MenuAudio::reportActivity();
    assert(registrations == 2 && !frames && !activeLogs);
    std::thread audio([] {
        mixer();
        mixer();
    });
    audio.join();
    MenuAudio::reportActivity();
    MenuAudio::reportActivity();
    // Exit in the middle of a frame. A failed deregistration must still
    // exclude late callbacks and let the existing one finish.
    holdFrame.store(true);
    std::thread lastFrame(mixer);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!inFrame.load()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    MenuAudio::shutdown();
    lastFrame.join();
    mixer();
    assert(!published && frames == 3 && activeLogs == 1 && removals == 1 && sleeps > 0);
    puts("Audio callback startup, registration failure and shutdown passed");
}
