#pragma once

#include <cstdint>
#include <utility>

// Both screens borrow their widgets from the window. Retire both only
// after TV and DRC have finished drawing, before requesting any handoff.
template<class Screen>
struct SplashTransition {
    uint64_t id = 0;
    Screen *pad = nullptr, *tv = nullptr;

    template<class Retire>
    uint64_t finish(bool interrupted, Retire retire) {
        if (!id || (!interrupted && !(pad->complete() && tv->complete()))) return 0;
        const auto old = std::exchange(*this, {});
        retire(old.pad);
        retire(old.tv);
        return old.id;
    }
};
