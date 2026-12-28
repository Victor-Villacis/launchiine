#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

// One menu-thread owner, one lazily created worker. The slot stays occupied
// until consumption, including a completed job whose dialog was canceled.
class LibraryWorker {
public:
    ~LibraryWorker() { stop(); }

    bool submit(std::function<void()> job) {
        if (!job || busy()) return false;
        {
            std::lock_guard<std::mutex> guard(lock);
            if (stopping) return false;
            if (!worker.joinable()) {
                try {
                    worker   = std::thread(&LibraryWorker::run, this);
                    workerId = worker.get_id();
                } catch (...) {
                    return false;
                }
            }
            state.store(State::Busy, std::memory_order_relaxed);
            pending.swap(job);
        }
        wake.notify_one();
        return true;
    }

    bool busy() const { return state.load(std::memory_order_acquire) != State::Idle; }

    // Only the render thread consumes results. No locking on idle frames.
    bool consume(bool &success) {
        const auto result = state.load(std::memory_order_acquire);
        if (result != State::Success && result != State::Failure) return false;
        success = result == State::Success;
        state.store(State::Idle, std::memory_order_relaxed);
        return true;
    }

    // Drain accepted work before shutting down. A job may request a stop,
    // but only the owner joins. The final result is still consumable.
    void stop() {
        {
            std::lock_guard<std::mutex> guard(lock);
            stopping = true;
            if (workerId == std::this_thread::get_id()) return;
        }
        wake.notify_one();
        if (worker.joinable()) worker.join();
    }

private:
    enum class State { Idle,
                       Busy,
                       Success,
                       Failure };
    std::atomic<State> state{State::Idle};
    std::mutex lock;
    std::condition_variable wake;
    std::function<void()> pending;
    bool stopping = false;
    std::thread worker;
    std::thread::id workerId;

    void run() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> guard(lock);
                wake.wait(guard, [this] { return stopping || pending; });
                if (!pending) return;
                job.swap(pending);
            }
            auto result = State::Success;
            try {
                job();
            } catch (...) {
                result = State::Failure;
            }
            // Finish all captured-object cleanup before publishing the result.
            job = {};
            state.store(result, std::memory_order_release);
        }
    }
};
