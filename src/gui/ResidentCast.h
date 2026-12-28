#pragma once

#include "game/QuickSettings.h"
#include <cstddef>
#include <new>

namespace Plaza {
    using Residents = QuickSettings::Residents;
    constexpr const char *castName(Residents kind) {
        switch (kind) {
            case Residents::Heroes:
                return "Arcade heroes";
            case Residents::Mixed:
                return "Visitors + heroes";
            case Residents::Custom:
                return "My character pack";
            default:
                return "Visitors";
        }
    }
    enum class PackStatus { Unused,
                            Loading,
                            Ready,
                            Unavailable };

    struct Resident {
        Residents kind;
        unsigned index;
    };

    // Keep the current cast visible while another one is being prepared.
    // The embedded visitors always exist before this object is advanced.
    class ResidentCast {
    public:
        static constexpr unsigned SIZE = 8;

        template<class Upload>
        bool advance(Residents choice, PackStatus status, unsigned count, Upload upload) {
            const auto before = active;
            if (choice == Residents::Visitors) active = choice;
            else if (choice == Residents::Custom) {
                if (status == PackStatus::Loading || status == PackStatus::Unused) return false;
                if (status != PackStatus::Ready || !count || count > SIZE) active = Residents::Visitors;
                else if (custom.step(count, [&](unsigned i) { return upload(Residents::Custom, i); }))
                    active = choice;
                else if (custom.failed)
                    active = Residents::Visitors;
            } else if (heroes.step(SIZE, [&](unsigned i) { return upload(Residents::Heroes, i); }))
                active = choice;
            else if (heroes.failed)
                active = Residents::Visitors;
            return before != active;
        }

        Resident at(unsigned i, unsigned visitor) const {
            // Keep consecutive walkers distinct even with only two or four
            // imported sprites. Mixed mode uses all eight of each group.
            if (active == Residents::Custom) return {Residents::Custom, i % custom.loaded};
            if (active == Residents::Mixed) return {i % 2 ? Residents::Heroes : Residents::Visitors, (i / 2) % SIZE};
            return {active, visitor % SIZE};
        }

        bool unavailable(Residents kind) const {
            return kind == Residents::Custom ? custom.failed : kind != Residents::Visitors && heroes.failed;
        }
        Residents current() const { return active; }

    private:
        struct Bank {
            unsigned loaded = 0;
            bool failed     = false;
            template<class Upload>
            bool step(unsigned total, Upload upload) {
                if (failed) return false;
                if (loaded < total) {
                    try {
                        failed = !upload(loaded);
                    } catch (const std::bad_alloc &) {
                        failed = true;
                    }
                    if (failed) return false;
                    ++loaded;
                }
                return loaded == total;
            }
        };
        Bank heroes, custom;
        Residents active = Residents::Visitors;
    };
} // namespace Plaza
