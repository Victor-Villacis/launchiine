// Reproduce libgui's registration from inside the constructor. A real AX
// frame can run before SoundHandler::instance() assigns the singleton.
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>

using AXResult                       = int32_t;
using AXFrameCallback                = void (*)();
constexpr AXResult AX_RESULT_SUCCESS = 0;
extern "C" AXResult __wrap_AXRegisterAppFrameCallback(AXFrameCallback);
extern "C" void __wrap_AXQuit();

static unsigned quits, voices;
static int workerToken;
static thread_local void *currentThread;
static void *OSGetCurrentThread() { return currentThread; }
extern "C" void __real_AXQuit() {
    assert(!voices);
    ++quits;
}

static AXFrameCallback mixer;
static bool published, fail, stall;
static std::atomic<bool> holdFrame{false}, inFrame{false};
static unsigned sleeps;
static unsigned OSMillisecondsToTicks(unsigned ms) { return ms; }
static void OSSleepTicks(unsigned ticks) {
    assert(ticks == 1 && published);
    ++sleeps;
    if (stall) return;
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

struct Voice {
    enum VoiceStates { STATE_STOPPED, STATE_START, STATE_PLAYING, STATE_STOP };
    VoiceStates state = STATE_STOPPED;
    bool acquired = true;
    uint32_t getState() const { return state; }
    void *getVoice() { return acquired ? this : nullptr; }
};

struct SoundDecoder {};
struct SoundHandler {
    Voice slots[16];
    SoundDecoder decoders[16];
    int missingVoice = -1, missingDecoder = -1;
    Voice *getVoice(int i) { return i >= 0 && i < 16 && i != missingVoice ? &slots[i] : nullptr; }
    SoundDecoder *getDecoder(int i) { return i >= 0 && i < 16 && i != missingDecoder ? &decoders[i] : nullptr; }
    static SoundHandler *instance() {
        if (published) return handlerInstance;
        static SoundHandler handler;
        std::thread worker([] {
            currentThread = &workerToken;
            voices        = 16;
            auto result   = __wrap_AXRegisterAppFrameCallback(axFrameCallback);
            assert(result == (fail ? -13 : 0));
        });
        worker.join();
        handlerInstance = &handler;
        published       = true;
        return handlerInstance;
    }
    void *getThread() const { return &workerToken; }
    static void DestroyInstance() {
        assert(!inFrame.load());
        if (!handlerInstance) return;
        // Pinned libgui asks AX to quit before its 16 Voice destructors.
        // Its base CThread destructor joins this worker.
        const auto before = quits;
        std::thread worker([before] {
            currentThread = &workerToken;
            __wrap_AXQuit();
            assert(quits == before && voices == 16);
            voices = 0;
        });
        worker.join();
        assert(quits == before);
        handlerInstance = nullptr;
        published       = false;
    }

protected:
    static inline SoundHandler *handlerInstance;
    static void axFrameCallback() {
        assert(published);
        ++frames;
        inFrame.store(true);
        while (holdFrame.load()) std::this_thread::yield();
        inFrame.store(false);
    }
};

#include "system/MenuAudio.cpp"

// Exercise the real effect owner without accessing any host storage.
#define LAUNCHIINE_CEMU_STRESS
#include "game/QuickSettings.h"
#include "resources/Resources.h"
#include <sys/stat.h>
static QuickSettings::State prefs;
const QuickSettings::State &QuickSettings::get() { return prefs; }
static const uint8_t sample[] = {1, 2, 3};
const uint8_t *Resources::GetFile(const char *name) {
    assert(!strncmp(name, "sfx_", 4));
    return sample;
}
uint32_t Resources::GetFileSize(const char *) { return sizeof(sample); }

static unsigned live, userSounds, plays;
// Reserve slot zero for music. The effect ID is not its mixer slot.
static constexpr int firstEffect = 1;
struct GuiSound {
    GuiSound(const uint8_t *data, int32_t size) : voice(firstEffect + live) {
        assert(published && data == sample && size == sizeof(sample));
        ++live;
    }
    explicit GuiSound(const char *path) : voice(firstEffect + live) {
        assert(published && strstr(path, "/open.ogg"));
        ++userSounds;
        ++live;
    }
    ~GuiSound() {
        assert(published && !inFrame.load() && live);
        --live;
    }
    void Play() {
        // GuiSound::Play first calls Stop. Entering with any other state
        // would block until the mixer acknowledges the stop.
        auto *handler = SoundHandler::instance();
        auto *slot    = handler->getVoice(voice);
        assert(slot && slot->getVoice() && handler->getDecoder(voice));
        assert(slot->getState() == Voice::STATE_STOPPED);
        slot->state = Voice::STATE_START;
        ++plays;
    }

protected:
    int32_t voice;
};
static int sampleStat(const char *path, struct stat *info) {
    if (!strstr(path, "/open.ogg")) return -1;
    info->st_size = 1024;
    return 0;
}
#define stat(path, info) sampleStat(path, info)
#include "game/Sounds.cpp"
#undef stat

static std::thread beginHeldFrame() {
    holdFrame.store(true);
    std::thread frame(mixer);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!inFrame.load()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    return frame;
}

int main() {
    assert(__wrap_AXRegisterAppFrameCallback(unrelated) == 123);
    MenuAudio::reportActivity();
    MenuAudio::shutdown();
    assert(!registrations && !activeLogs && !removals && !quits);
    __wrap_AXQuit(); // No libgui shutdown in progress.
    assert(quits == 1);

    fail = true;
    Sounds::init();
    assert(!live && !Sounds::activeCount());
    MenuAudio::shutdown(Sounds::shutdown);
    assert(failures == 1 && !mixer && !removals && quits == 2);

    fail = false;
    assert(MenuAudio::start() && MenuAudio::start());
    prefs.effects = false;
    Sounds::play(Sounds::Id::Open);
    assert(!live && !plays);
    prefs.effects = true;
    Sounds::play(Sounds::Id::Open);
    Sounds::play(Sounds::Id::Count);
    Sounds::play(static_cast<Sounds::Id>(-1));
    Sounds::init();
    assert(live == 8 && userSounds == 1 && plays == 1 && Sounds::activeCount() == live);
    // A replacement dialog can request the same effect before the mixer
    // has processed its first start. Other effects should still play.
    auto *handler = SoundHandler::instance();
    auto *open    = handler->getVoice(firstEffect + (int) Sounds::Id::Open);
    assert(open->state == Voice::STATE_START);
    for (int i = 0; i < 100; ++i) Sounds::play(Sounds::Id::Open);
    Sounds::play(Sounds::Id::Back);
    assert(plays == 2);
    open->state = Voice::STATE_PLAYING;
    Sounds::play(Sounds::Id::Open);
    assert(plays == 2);
    open->state = Voice::STATE_STOP;
    Sounds::play(Sounds::Id::Open);
    assert(plays == 2);
    open->state = Voice::STATE_STOPPED;
    Sounds::play(Sounds::Id::Open);
    assert(plays == 3 && open->state == Voice::STATE_START);

    const int menu = firstEffect + (int) Sounds::Id::Menu;
    handler->missingVoice = menu;
    Sounds::play(Sounds::Id::Menu);
    handler->missingVoice = -1;
    handler->getVoice(menu)->acquired = false;
    Sounds::play(Sounds::Id::Menu);
    handler->getVoice(menu)->acquired = true;
    handler->missingDecoder = menu;
    Sounds::play(Sounds::Id::Menu);
    assert(plays == 3);
    handler->missingDecoder = -1;
    Sounds::play(Sounds::Id::Menu);
    assert(plays == 4 && handler->getVoice(menu)->state == Voice::STATE_START);
    puts("PASS queued, playing, stopping, completed and unavailable sound effects");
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
    unsigned cleanups  = 0;
    auto releaseSounds = [&] {
        // GuiSound::~GuiSound calls the live singleton's RemoveDecoder().
        assert(published && !inFrame.load() && removals == cleanups + 1);
        assert(live == 8);
        Sounds::shutdown();
        Sounds::shutdown();
        assert(!live && !Sounds::activeCount());
        ++cleanups;
    };
    auto lastFrame = beginHeldFrame();
    MenuAudio::shutdown(releaseSounds);
    lastFrame.join();
    mixer();
    assert(!published && frames == 3 && activeLogs == 1 && removals == 1 && cleanups == 1 && sleeps > 0);
    assert(quits == 3 && !voices);

    // If the mixer stalls, both the handler and its sounds must survive.
    // A second shutdown cannot bypass the guard just because READY is clear.
    assert(MenuAudio::start());
    Sounds::init();
    assert(live == 8 && userSounds == 2);
    stall             = true;
    sleeps            = 0;
    auto delayedFrame = beginHeldFrame();
    MenuAudio::shutdown(releaseSounds);
    assert(published && inFrame.load() && removals == 2 && cleanups == 1 && sleeps == 100);
    assert(!MenuAudio::start() && registrations == 3);
    MenuAudio::shutdown(releaseSounds);
    assert(published && inFrame.load() && removals == 2 && cleanups == 1 && sleeps == 200);
    assert(quits == 3 && voices == 16 && live == 8);
    holdFrame.store(false);
    delayedFrame.join();
    mixer();
    assert(frames == 4);
    MenuAudio::shutdown(releaseSounds);
    assert(!published && removals == 2 && cleanups == 2 && sleeps == 200);
    assert(quits == 4 && !voices);
    puts("Audio callback startup, registration failure, decoder cleanup, stalled shutdown and voice release before AXQuit passed");
}
