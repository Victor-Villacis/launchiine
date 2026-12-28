#pragma once
#include "game/QuickSettings.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <new>
#include <vector>

// All coordinates use the menu's 1280 x 720 space. The scene has no hit
// targets, account data, file handles or network state.
namespace Plaza {
    using Mode = QuickSettings::Plaza;
    constexpr bool background(Mode m) { return m == Mode::Background || m == Mode::Both; }
    constexpr bool companion(Mode m) { return m == Mode::Companion || m == Mode::Both; }

    // Quick switching is temporary. Remember a choice only in Change view.
    // Changing profiles also drops any temporary override.
    class Switcher {
    public:
        Mode current(Mode saved, bool personal) {
            if (personal != lastPersonal || saved != lastSaved) clear();
            lastPersonal = personal;
            lastSaved    = saved;
            return temporary ? preview : saved;
        }
        void clear() { temporary = false; }
        Mode cycle(Mode saved, bool personal, bool right) {
            auto m            = current(saved, personal);
            const bool behind = background(saved);
            const auto normal = behind ? Mode::Background : Mode::Off;
            const auto plaza  = behind ? Mode::Both : Mode::Companion;
            temporary         = true;
            if (m == Mode::Gallery) preview = right ? normal : plaza;
            else if (companion(m))
                preview = right ? Mode::Gallery : normal;
            else
                preview = right ? plaza : Mode::Gallery;
            return preview;
        }

    private:
        bool temporary = false, lastPersonal = false;
        Mode lastSaved = Mode::Off, preview = Mode::Off;
    };

    // Isolate allocation failures. The gallery can still be used if the courtyard
    // is unavailable, and the grid backdrop requires no caption or courtyard.
    struct Failures {
        bool caption = false, crowd = false, courtyard = false, gallery = false;
        template<class Load>
        static bool prepare(bool &failed, Load load) {
            if (failed) return false;
            try {
                failed = !load();
            } catch (const std::bad_alloc &) {
                failed = true;
            }
            return !failed;
        }
        bool blocks(Mode mode) const {
            if (mode == Mode::Off) return false;
            if (mode == Mode::Gallery) return gallery || caption;
            return crowd || (companion(mode) && (courtyard || caption));
        }
    };

    struct Pose {
        float x, y, scale, step, bounce, wave, speech;
        unsigned color, icon;
    };

    struct Path {
        float x, y, radius, rise, scale;
    };

    struct Exhibit {
        float x, y, size;
    };
    constexpr std::array<Exhibit, 5> tiles{{{-490, 14, 122}, {-279, 205, 106}, {0, 86, 146}, {279, 205, 106}, {490, 14, 122}}};
    // Keep the current game in front even at a library boundary. Never
    // substitute games from outside a folder or the current search.
    inline std::array<uint64_t, 5> exhibits(const std::vector<uint64_t> &order, int slot, uint64_t id) {
        std::array<uint64_t, 5> ids{};
        if (!id || slot < 0 || size_t(slot) >= order.size() || order[slot] != id) return ids;
        ids[2]                     = id;
        constexpr unsigned sides[] = {1, 3, 0, 4};
        unsigned n                 = 0;
        for (unsigned d = 1; d <= 4 && n < 4; ++d) {
            if (size_t(slot) >= d) ids[sides[n++]] = order[slot - d];
            if (n < 4 && size_t(slot) + d < order.size()) ids[sides[n++]] = order[slot + d];
        }
        return ids;
    }

    // Each group uses one shared sprite per person with contact shadow.
    // Place distant visitors first so those close to the camera overlap them.
    constexpr std::array<Path, 30> square{{{-353, 86, 18, 7, .44f}, {279, 90, 18, 7, .44f}, {-264, 83, 16, 7, .46f}, {211, 86, 29, 6, .46f}, {-300, 57, 18, 8, .48f}, {321, 56, 15, 8, .48f}, {-205, 50, 26, 7, .49f}, {246, 47, 17, 9, .5f}, {-85, -55, 24, 13, .56f}, {53, -57, 18, 12, .57f}, {-2, -70, 16, 8, .57f}, {-518, -102, 21, 10, .57f}, {456, -102, 17, 9, .57f}, {-446, -107, 19, 9, .58f}, {532, -105, 23, 7, .58f}, {-46, -105, 20, 8, .6f}, {101, -118, 31, 14, .61f}, {-184, -126, 42, 15, .63f}, {256, -142, 64, 18, .62f}, {-380, -153, 39, 12, .65f}, {-490, -157, 17, 8, .66f}, {495, -155, 15, 11, .66f}, {394, -171, 32, 12, .68f}, {-116, -173, 25, 9, .67f}, {-308, -224, 75, 21, .72f}, {194, -232, 84, 22, .74f}, {-510, -259, 69, 17, .74f}, {491, -252, 70, 14, .75f}, {-30, -287, 115, 22, .78f}, {319, -302, 69, 19, .83f}}};
    constexpr std::array<Path, 6> promenade{{{-506, 118, 30, 39, .66f}, {502, 169, 35, 36, .57f}, {-505, -170, 40, 44, .76f}, {510, -168, 35, 53, .71f}, {-304, -304, 138, 6, .61f}, {284, -305, 170, 10, .63f}}};
    constexpr Path featured{-155, -290, 98, 12, .92f};
    constexpr Path margin{500, -42, 30, 184, .76f};

    class Scene {
    public:
        void advance(uint64_t id, bool animate, bool paused) {
            if (id != focus) {
                focus    = id;
                reaction = animate ? 42 : 0;
            }
            if (!animate) {
                reaction = 0;
                return;
            }
            if (paused) return;
            if (reaction) --reaction;
            frame = (frame + 1) % PERIOD;
        }

        Pose sample(const Path &p, unsigned i, bool featuredPlayer = false) const {
            static const Motion motion;
            const unsigned offset = (frame + i * 137) % PERIOD;
            const unsigned phase  = offset % 720;
            const auto &pose      = motion.stride[phase % 360];
            const float progressX = phase < 360 ? pose.progress : 1.f - pose.progress;
            const bool happy      = reaction && (featuredPlayer || (i + unsigned(focus >> 8)) % 3 == 0);
            float speech          = pose.speech;
            if (happy) speech = std::max(speech, std::min(1.f, std::min(float(reaction), 42.f - reaction) / 7.f));

            return {p.x + (2.f * progressX - 1.f) * p.radius,
                    p.y + p.rise * motion.rise[phase], p.scale, pose.step, pose.bounce,
                    (happy || phase % 360 >= 255) ? pose.wave : -pose.step * 4.f,
                    speech,
                    (i * 5 + 2) % 8, happy ? 0u : ((offset + 151) / 360 + i) % 5};
        }
        float lift() const { return std::sin((frame % 240) * 6.283185307f / 240.f) * 5.f; }
        uint32_t ticks() const { return frame; }
        static constexpr uint32_t PERIOD = 3600;

    private:
        // Walking repeats every 360 ticks. Only direction and height differ
        // on the return journey. Share one table across all visitors and screens.
        struct Motion {
            struct Stride {
                float progress, step, bounce, wave, speech;
            };
            Stride stride[360];
            float rise[720];
            Motion() {
                constexpr float tau = 6.283185307f;
                for (unsigned i = 0; i < 720; ++i) rise[i] = std::sin(i * tau / 720.f);
                for (unsigned i = 0; i < 360; ++i) {
                    auto &s             = stride[i];
                    const float u       = i / 255.f;
                    const float pace    = std::clamp(std::min(u, 1.f - u) * 8.f, 0.f, 1.f);
                    const auto chatting = (i + 151) % 360;
                    s.progress          = (1.f - std::cos(std::min(u, 1.f) * tau * .5f)) * .5f;
                    s.step              = std::sin(i * tau / 34.f) * pace;
                    s.bounce            = std::abs(s.step) * 4.f + 1.4f * std::sin((i % 120) * tau / 120.f);
                    s.wave              = 12.f + 9.f * std::sin((i % 30) * tau / 30.f);
                    s.speech            = std::clamp(std::min(float(chatting), 96.f - chatting) / 12.f, 0.f, 1.f);
                }
            }
        };

        uint64_t focus = 0;
        uint32_t frame = 0, reaction = 0;
    };
} // namespace Plaza
