#include "game/LibraryWorker.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <future>
#include <memory>

using namespace std::chrono_literals;

static bool result(LibraryWorker &worker) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    bool success        = false;
    while (!worker.consume(success)) {
        assert(worker.busy() && std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    assert(!worker.busy());
    assert(!worker.consume(success)); // A result belongs to one render frame.
    return success;
}

static void slotAndReuse() {
    std::promise<void> started, resume;
    auto gate        = resume.get_future();
    const auto owner = std::this_thread::get_id();
    std::thread::id workerId;
    int value = 0;
    LibraryWorker worker;
    bool success = true;
    assert(!worker.busy() && !worker.consume(success) && success);
    assert(!worker.submit({}));
    assert(worker.submit([&] {
        workerId = std::this_thread::get_id();
        assert(workerId != owner);
        assert(!worker.submit([] { assert(false); })); // Reentrant submission.
        started.set_value();
        gate.wait();
        value = 17;
    }));
    assert(started.get_future().wait_for(10s) == std::future_status::ready);
    assert(worker.busy() && !worker.consume(success) && success);
    assert(!worker.submit([] { assert(false); }));
    resume.set_value();
    assert(result(worker) && value == 17);

    // Non-atomic payloads are published by consume(), including failed jobs.
    // A thread-local counter detects teardown even if an OS recycles thread IDs.
    for (int i = 1; i <= 1000; ++i) {
        auto capture                      = std::make_shared<int>(i);
        const std::weak_ptr<int> released = capture;
        assert(worker.submit([&, input = std::move(capture)] {
            static thread_local int sequence = 0;
            assert(std::this_thread::get_id() == workerId && ++sequence == *input);
            value = *input;
            if (value % 17 == 0) throw value;
        }));
        assert(worker.busy() && !worker.submit([] { assert(false); }));
        assert(result(worker) == (i % 17 != 0));
        assert(value == i && released.expired());
    }
    worker.stop();
    worker.stop();
    assert(!worker.busy() && !worker.submit([] { assert(false); }));
}

static void shutdown() {
    LibraryWorker unused;
    unused.stop();
    unused.stop();
    assert(!unused.busy() && !unused.submit([] { assert(false); }));

    // Signal immediately, racing both a freshly started and a sleeping worker.
    for (int i = 0; i < 64; ++i) {
        int count = 0;
        LibraryWorker worker;
        if (i % 2) {
            assert(worker.submit([] {}));
            assert(result(worker));
        }
        assert(worker.submit([&] {
            ++count;
            if (i % 3 == 0) throw i;
        }));
        worker.stop();
        worker.stop();
        assert(count == 1 && worker.busy());
        assert(result(worker) == (i % 3 != 0));
        assert(!worker.submit([] { assert(false); }));
    }

    int runs = 0;
    {
        LibraryWorker worker;
        assert(worker.submit([&] { ++runs; }));
    }
    assert(runs == 1);

    LibraryWorker worker;
    assert(worker.submit([&] {
        worker.stop();
        ++runs;
    }));
    assert(result(worker) && runs == 2);
    assert(!worker.submit([] { assert(false); }));
    worker.stop();
}

int main() {
    slotAndReuse();
    shutdown();
    puts("Library worker PASS for reuse, callback failures, reentrancy, result ownership and draining shutdown");
}
