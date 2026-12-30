#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace LoopPcm {
    // Preserve libgui's left-channel output. Its 20220109 stereo path
    // instead treats the output byte count as a count of int16_t samples.
    inline int left(uint8_t *data, int bytes, bool wide) {
        const int stride = wide ? 2 : 1;
        const int frames = bytes / (2 * stride);
        for (int i = 1; i < frames; ++i) {
            data[i * stride] = data[i * 2 * stride];
            if (wide) data[i * stride + 1] = data[i * 2 * stride + 1];
        }
        return frames * stride;
    }

    // The PCM is still interleaved. Only the left channel reaches AX.
    // The embedded track has a near-silent tail, then a nonzero attack.
    // Blend from the actual final sample over 3 ms. No time shift, extra
    // decoder, lookahead buffer or destructive change to the Ogg file.
    class Join {
    public:
        void rewind(unsigned rate) {
            anchor = last;
            span   = std::max(2u, rate * 3 / 1000);
            at     = 0;
        }

        void process(uint8_t *pcm, unsigned frames) {
            if (!frames) return;
            for (unsigned i = 0; i < frames && at < span; ++i, ++at) {
                int16_t sample;
                std::memcpy(&sample, pcm + 4 * i, 2);
                if (!at) jump = int(sample) - int(anchor);
                const float x    = float(at) / float(span - 1);
                const float gain = x * x * (3.0f - 2.0f * x);
                // Preserve both endpoints exactly, even at full scale.
                if (!at) sample = anchor;
                else if (at + 1 < span)
                    sample = static_cast<int16_t>(anchor + (sample - anchor) * gain);
                std::memcpy(pcm + 4 * i, &sample, 2);
                if (!at) joined = int(sample) - int(anchor);
            }
            std::memcpy(&last, pcm + 4 * (frames - 1), 2);
        }
        int rawStep() const { return jump; }
        int joinedStep() const { return joined; }

    private:
        int16_t last = 0, anchor = 0;
        unsigned at = 0, span = 0;
        int jump = 0, joined = 0;
    };

    // Stop on a broken seek or empty stream, even when looping. A
    // legitimate short loop may wrap more than once in the same block.
    template<class Read, class Rewind>
    int fill(uint8_t *dest, int capacity, bool loop, bool &eof, Read read, Rewind rewind) {
        int used   = 0;
        bool retry = false;
        // The decoder lock is shared with AX. Bound failed AND tiny
        // successful replays so a bad override cannot monopolize it.
        unsigned rewinds = 0;
        while (used < capacity) {
            const int count = read(dest + used, capacity - used);
            if (count > 0 && count <= capacity - used) {
                used += count;
                retry = false;
            } else if (count == 0 && loop && !retry && rewinds++ < 32 && rewind()) {
                retry = true;
            } else {
                eof = true;
                break;
            }
        }
        return used;
    }
} // namespace LoopPcm
