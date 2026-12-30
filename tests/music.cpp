#include <algorithm>
// Run the actual libgui adapter with a small, guarded ring and synthetic PCM.
// No system audio service, network, music files or device needed.
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static int fallback, flushes, reports, errors;
static void DEBUG_FUNCTION_LINE(const char *msg, ...) {
    if (strstr(msg, "Music wrap")) ++reports;
    if (strstr(msg, "decoder stopped")) ++errors;
}
static void DCFlushRange(uint8_t *, int bytes) {
    assert(bytes > 0 && bytes <= 1024);
    ++flushes;
}

struct Ring {
    unsigned playing = 0;
    std::array<bool, 8> ready{};
    std::array<int, 8> lengths{};
    std::array<std::vector<uint8_t>, 8> blocks;
    Ring() {
        for (auto &block : blocks) block.resize(1024);
    }
    int Size() const { return blocks.size(); }
    int Which() const { return playing; }
    bool IsBufferReady(int i) const { return ready.at(i); }
    void SetBufferReady(int i, bool value) { ready.at(i) = value; }
    void SetBufferSize(int i, int n) { lengths.at(i) = n; }
    uint8_t *GetBuffer(int i) { return blocks.at(i).data(); }
};

struct SoundDecoder {
    bool badSeek = false, stereo = true, locked = false, negativeEOF = false;
    int pos = 0, seeks = 0, reads = 0;
    std::vector<uint8_t> source;
    void Lock() {
        assert(!locked);
        locked = true;
    }
    void Unlock() {
        assert(locked);
        locked = false;
    }
    void SetLoop(bool loop) {
        assert(locked);
        Loop = loop;
    }
    int Tell() { return pos; }
    int Read(uint8_t *dest, int capacity, int where) {
        ++reads;
        assert(where == pos && capacity > 0);
        int n = std::min({capacity, 44, int(source.size()) - pos});
        if (!n) return negativeEOF ? -1 : 0;
        std::memcpy(dest, source.data() + pos, n);
        pos += n;
        return n;
    }
    int Rewind() {
        ++seeks;
        if (badSeek) return -1;
        pos = 0;
        return 0;
    }
    bool IsStereo() { return stereo; }
    bool Is16Bit() { return true; }
    int GetSampleRate() { return 44100; }
    Ring &ring() { return SoundBuffer; }
    bool failed() const { return EndOfFile && !Decoding; }
    void fixture(int frames) {
        source.resize(frames * 4);
        for (int i = 0; i < frames; ++i) {
            int16_t l = i == frames - 1 ? -1000 : 2000, r = 19000;
            std::memcpy(&source[i * 4], &l, 2);
            std::memcpy(&source[i * 4 + 2], &r, 2);
        }
    }

protected:
    bool file_fd = true, EndOfFile = false, ExitRequested = false;
    bool Loop = false, Decoding = false;
    int whichLoad = 0, SoundBlockSize = 1024;
    Ring SoundBuffer;
};
struct AXVoice {
    unsigned blocks = 0;
};
static unsigned AXGetVoiceLoopCount(AXVoice *v) { return v->blocks; }
struct Voice {
    AXVoice ax;
    void *getVoice() { return &ax; }
};
struct SoundHandler {
    SoundDecoder *decoder = nullptr;
    Voice v;
    static SoundHandler *instance() {
        static SoundHandler s;
        return &s;
    }
    Voice *getVoice(int i) {
        assert(i == 0);
        return &v;
    }
    SoundDecoder *getDecoder(int i) {
        assert(i == 0);
        return decoder;
    }
};
struct GuiSound {
    int voice = 0;
    GuiSound(const uint8_t *, int) {}
    explicit GuiSound(const char *) {}
    virtual ~GuiSound() = default;
};
extern "C" void __real__ZN12SoundDecoder6DecodeEv(SoundDecoder *) { ++fallback; }

#include "system/MenuMusic.cpp"

static int16_t sample(const std::vector<uint8_t> &bytes, size_t i) {
    int16_t result;
    assert(2 * i + 2 <= bytes.size());
    std::memcpy(&result, bytes.data() + 2 * i, 2);
    return result;
}

static void boundaries() {
    for (int wide : {0, 1}) {
        for (int bytes : {0, 1, 2, 3, 4, 5, 6, 7, 2047, 4096, 16383, 16384}) {
            std::vector<uint8_t> block(bytes);
            for (int i = 0; i < bytes; ++i) block[i] = i % 239;
            const auto before = block;
            int kept          = LoopPcm::left(block.data(), bytes, wide);
            const int width   = wide + 1;
            assert(kept == bytes / (width * 2) * width);
            for (int i = 0; i < kept; ++i) assert(block[i] == before[(i / width) * width * 2 + i % width]);
            for (int i = kept; i < bytes; ++i) assert(block[i] == before[i]);
        }
    }
    for (unsigned split = 0; split <= 160; ++split) {
        LoopPcm::Join splice;
        std::array<int16_t, 320> frames{};
        frames.fill(-32768);
        auto *p = reinterpret_cast<uint8_t *>(frames.data());
        splice.process(p, 160);
        frames.fill(32767);
        splice.rewind(44100);
        splice.process(p, split);
        splice.process(p + split * 4, 160 - split);
        assert(splice.rawStep() == 65535 && splice.joinedStep() == 0);
        assert(frames[0] == -32768 && frames[262] == 32767);
        for (size_t i = 0; i < 160; ++i) {
            assert(frames[i * 2 + 1] == 32767);
            if (i) assert(frames[2 * i] >= frames[2 * i - 2]);
            if (i >= 131) assert(frames[i * 2] == 32767);
        }
    }
}

int main() {
    boundaries();
    auto *handler = SoundHandler::instance();
    // Simulate a failing first seek, without relying on a successful wrap to report it.
    SoundDecoder broken;
    broken.badSeek   = true;
    handler->decoder = &broken;
    auto *track      = MenuMusic::bundled(nullptr, 0);
    __wrap__ZN12SoundDecoder6DecodeEv(&broken);
    MenuMusic::report();
    MenuMusic::report();
    assert(broken.failed() && broken.seeks == 1 && errors == 1);
    delete track;
    SoundDecoder complete;
    complete.fixture(1531);
    handler->decoder = &complete;
    track            = MenuMusic::bundled(nullptr, 0);
    assert(!complete.locked);
    __wrap__ZN12SoundDecoder6DecodeEv(&complete);
    auto &r = complete.ring();
    assert(flushes == 6 && !r.ready[6] && !r.ready[7] && complete.seeks == 1);
    assert(sample(r.blocks[0], 0) == 2000 && sample(r.blocks[5], 250) == -1000);
    assert(sample(r.blocks[5], 251) == -1000 && sample(r.blocks[5], 255) > -1000);
    assert(rawStep.load() == 3000 && joinedStep.load() == 0 && decoded.load() == 1531);
    MenuMusic::report();
    assert(!reports);
    handler->v.ax.blocks = 1;
    MenuMusic::report();
    MenuMusic::report();
    assert(reports == 1);
    r.playing  = 2;
    r.ready[0] = r.ready[1] = false;
    __wrap__ZN12SoundDecoder6DecodeEv(&complete);
    assert(r.ready[6] && r.ready[7] && r.lengths[6] == 512);
    assert(sample(r.blocks[6], 0) > sample(r.blocks[5], 255) && sample(r.blocks[6], 126) == 2000);
    assert(!r.ready[0] && !r.ready[1]);
    delete track;
    for (int frames : {0, 1, 1531}) {
        SoundDecoder custom;
        custom.fixture(frames);
        custom.negativeEOF = true;
        handler->decoder   = &custom;
        track              = MenuMusic::custom("test");
        __wrap__ZN12SoundDecoder6DecodeEv(&custom);
        if (frames == 1531) {
            assert(!custom.failed() && custom.seeks == 1);
            assert(sample(custom.ring().blocks[5], 251) == 2000);
        } else {
            assert(custom.failed() && custom.seeks <= 32);
            assert(custom.reads <= 66);
        }
        delete track;
    }
    SoundDecoder mono;
    mono.stereo = false;
    __wrap__ZN12SoundDecoder6DecodeEv(&mono);
    assert(fallback == 1 && !mono.reads);
    puts("PASS PCM bounds, 161 split points, stereo ring, loop continuity, AX progress, custom cues, empty and failed reads");
}
