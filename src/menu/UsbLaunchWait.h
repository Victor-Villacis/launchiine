#pragma once

#include <cstdint>
#include <functional>
#include <utility>

// A USB tile can be visible before its reader has finished a filesystem
// call. Wait on the render thread one frame at a time. Only Ready hands
// ownership of the pause to the caller for a fresh title check.
class UsbLaunchWait {
public:
    enum class Result { Ready,
                        Busy,
                        Unavailable,
                        Cancelled };
    using Callback = std::function<void(Result)>;

    bool pending() const { return !!completion; }

    bool begin(int64_t until, Callback done) {
        if (pending() || !done) return false;
        deadline   = until;
        completion = std::move(done);
        return true;
    }

    template<class Titles>
    void poll(Titles &titles, int64_t now) {
        if (!pending()) return;
        if (now >= deadline) return finish(titles, Result::Busy);
        if (!titles.pauseForLaunch()) return;
        const auto status = titles.usbStatus();
        if (status.mediaError || status.scanFailed() || !status.latestGames) return finish(titles, Result::Unavailable);
        finish(titles, Result::Ready);
    }

    template<class Titles>
    void cancel(Titles &titles) {
        if (pending()) finish(titles, Result::Cancelled);
    }

private:
    template<class Titles>
    void finish(Titles &titles, Result result) {
        if (result != Result::Ready) titles.setPaused(false);
        auto done = std::exchange(completion, {});
        done(result);
    }

    Callback completion;
    int64_t deadline = 0;
};
