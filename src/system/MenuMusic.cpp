#include "MenuMusic.h"
#include "LoopPcm.h"
#include "utils/logger.h"
#include <atomic>
#include <coreinit/cache.h>
#include <gui/GuiSound.h>
#include <gui/sounds/SoundHandler.hpp>

// libgui 20220109 exposes the virtual decoder pump through its Ogg, MP3
// and WAV vtables. Intercept only that entry in this RPX. Keep the library
// responsible for codecs, locking, AX playback, sample rate and ownership.
extern "C" void __real__ZN12SoundDecoder6DecodeEv(SoundDecoder *);

namespace {
    std::atomic<SoundDecoder *> embedded{nullptr};
    // Worker-only state. The menu thread reads only the published counters.
    LoopPcm::Join join;
    unsigned pendingFrames = 0;
    std::atomic<unsigned> passes{0}, decoded{0}, failures{0};
    std::atomic<int> rawStep{0}, joinedStep{0};
    int musicVoice = -1;

    class Track final : public GuiSound {
    public:
        Track(const uint8_t *data, int length) : GuiSound(data, length) { configure(true); }
        explicit Track(const char *path) : GuiSound(path) { configure(false); }
        ~Track() override {
            embedded.store(nullptr, std::memory_order_release);
            musicVoice = -1;
        }

    private:
        void configure(bool bundled) {
            // The GuiSound constructor already woke the worker. SetLoop
            // touches EOF state, so synchronize it with the first fill.
            auto *decoder = SoundHandler::instance()->getDecoder(voice);
            if (!decoder) return;
            decoder->Lock();
            decoder->SetLoop(true);
            if (bundled) {
                musicVoice = voice;
                embedded.store(decoder, std::memory_order_release);
            }
            decoder->Unlock();
        }
    };

    // Access the protected ring through member pointers, without casting
    // the decoder to a derived type or depending on field offsets.
    struct Pump : SoundDecoder {
        static void run(SoundDecoder &d) {
            auto &eof = d.*&Pump::EndOfFile;
            if (!(d.*&Pump::file_fd) || d.*&Pump::ExitRequested || eof) return;
            const bool stereo = d.IsStereo();
            const bool repeat = d.*&Pump::Loop;
            if (!stereo && !repeat) return __real__ZN12SoundDecoder6DecodeEv(&d);
            const bool smooth = stereo && d.Is16Bit() && embedded.load(std::memory_order_acquire) == &d;
            auto &ring        = d.*&Pump::SoundBuffer;
            auto &slot        = d.*&Pump::whichLoad;
            auto &active      = d.*&Pump::Decoding;
            const int limit   = d.*&Pump::SoundBlockSize;
            const int size    = ring.Size();
            if (size < 3 || limit <= 0) return;
            active = true;
            // Keep the two blocks owned by the hardware out of the refill.
            const int stop = (ring.Which() + size - 2) % size;
            for (int i = 0; i < size && !eof && slot != stop && !ring.IsBufferReady(slot); ++i) {
                auto *data = ring.GetBuffer(slot);
                if (!data) {
                    d.*&Pump::ExitRequested = true;
                    break;
                }
                auto read = [&](uint8_t *dst, int bytes) {
                    const int n = d.Read(dst, bytes, d.Tell());
                    // MP3 can signal EOF with a negative read. The embedded
                    // Ogg stream uses zero for EOF and negative for errors.
                    if (!smooth && n < 0) return 0;
                    if (smooth && n > 0 && n <= bytes) {
                        if (n % 4) return -1;
                        join.process(dst, n / 4);
                        if (pendingFrames) {
                            decoded.store(pendingFrames, std::memory_order_relaxed);
                            rawStep.store(join.rawStep(), std::memory_order_relaxed);
                            joinedStep.store(join.joinedStep(), std::memory_order_relaxed);
                            pendingFrames = 0;
                            passes.fetch_add(1, std::memory_order_release);
                        }
                    }
                    return n;
                };
                auto rewind = [&] {
                    const int bytes = d.Tell();
                    if (d.Rewind() != 0) return false;
                    if (smooth) {
                        pendingFrames = bytes / 4;
                        join.rewind(d.GetSampleRate());
                    }
                    return true;
                };
                int count = LoopPcm::fill(data, limit, repeat, eof, read, rewind);
                if (smooth && eof) failures.fetch_add(1, std::memory_order_relaxed);
                if (stereo) count = LoopPcm::left(data, count, d.Is16Bit());
                if (!count) break;
                DCFlushRange(data, count);
                ring.SetBufferSize(slot, count);
                ring.SetBufferReady(slot, true);
                slot = (slot + 1) % size;
            }
            active = false;
        }
    };
} // namespace

extern "C" void __wrap__ZN12SoundDecoder6DecodeEv(SoundDecoder *decoder) {
    Pump::run(*decoder);
}

GuiSound *MenuMusic::bundled(const uint8_t *data, int length) {
    return new Track(data, length);
}

GuiSound *MenuMusic::custom(const char *path) {
    return new Track(path);
}

void MenuMusic::report() {
    static unsigned reported = 0, reportedErrors = 0;
    const auto errors = failures.load(std::memory_order_relaxed);
    if (errors != reportedErrors) {
        DEBUG_FUNCTION_LINE("Music decoder stopped after a read or seek failure");
        reportedErrors = errors;
    }
    const auto count = passes.load(std::memory_order_acquire);
    if (count == reported || musicVoice < 0) return;
    auto *voice = SoundHandler::instance()->getVoice(musicVoice);
    if (!voice || !voice->getVoice()) return;
    const auto blocks = AXGetVoiceLoopCount(static_cast<AXVoice *>(voice->getVoice()));
    const auto frames = decoded.load(std::memory_order_relaxed);
    if (uint64_t(blocks) * 4096 <= uint64_t(count) * frames) return;
    reported = count;
    DEBUG_FUNCTION_LINE("Music wrap=%u frames=%u blocks=%u raw_step=%d joined_step=%d errors=%u", count, frames, blocks, rawStep.load(), joinedStep.load(), errors);
}
