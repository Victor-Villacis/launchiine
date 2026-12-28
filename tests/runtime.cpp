// Execute the production render helpers with console calls replaced in memory.
#include "fs/FileIO.h"
#include "menu/ScreenPreference.h"
#include "gui/GameIconModel.h"
#include <fstream>
#include <thread>
#include "utils/FrameMetrics.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
    unsigned deleted = 0;
    bool createOk = true;
    unsigned resumes = 0, joins = 0;
    int allocation = 0, failAt = 0;
    void *allocate(size_t alignment, size_t bytes) {
        if (++allocation == failAt) return nullptr;
        void *p = nullptr;
        return posix_memalign(&p, alignment, bytes) ? nullptr : p;
    }
}

struct OSThread {};
using OSThreadAttributes = uint8_t;
constexpr auto OS_THREAD_ATTRIB_AFFINITY_CPU1 = 2;
using OSThreadEntryPointFn = int (*)(int, const char **);
bool OSCreateThread(OSThread *thread, OSThreadEntryPointFn, int, char *, void *top, uint32_t size, int priority, OSThreadAttributes flags) {
    assert(thread && top && size == 0x800000 && priority == 0 && flags == 0x12);
    return createOk;
}
void OSResumeThread(OSThread *) { ++resumes; }
bool OSJoinThread(OSThread *, int *) {
    ++joins;
    return true;
}
#define memalign allocate
#include "system/RenderThread.h"
#undef memalign

void DEBUG_FUNCTION_LINE(const char *, ...) {}
struct GuiElement {
    GuiElement *child = nullptr;
    ~GuiElement();
};
#include "utils/AsyncExecutor.cpp"
GuiElement::~GuiElement() {
    ++deleted;
    AsyncExecutor::pushForDelete(child);
}

static void testSwaps() {
    ScreenPreference swap;
    int writes = 0;
    bool onTv = true;
    swap.load(onTv);
    auto remember = [&](bool choice) { ++writes; onTv = choice; return true; };
    for (int n = 0; n < 100; ++n) {
        swap.change(n % 2 != 0);
        assert(swap.advance(remember));
    }
    assert(swap.advance(remember, true) && !writes);
    swap.change(false);
    for (unsigned n = 1; n < ScreenPreference::SETTLE_FRAMES; ++n) assert(swap.advance(remember) && !writes);
    assert(swap.advance(remember) && !onTv && writes == 1);
    swap.change(true);
    assert(!swap.advance([](bool) { return false; }, true));
    for (int n = 0; n < 100; ++n) assert(swap.advance(remember) && writes == 1);
    swap.change(true);
    assert(swap.advance(remember, true) && writes == 2 && onTv);
    assert(swap.advance(remember, true) && writes == 2);
    puts("Screen swaps PASS (100 rapid swaps with zero writes, settled and exit flush, failure without retry loop)");
}

static void testLifecycle() {
    for (int failure : {1, 2, 0}) {
        allocation = 0;
        failAt = failure;
        createOk = failure != 0;
        assert(!RenderThread::run(nullptr, nullptr));
        assert(!resumes && !joins);
    }
    createOk = true;
    assert(RenderThread::run(nullptr, nullptr));
    assert(resumes == 1 && joins == 1);

    // Include wraparound, reentrant destruction and a foreground shutdown.
    frame = UINT32_MAX;
    AsyncExecutor::pushForDelete(new GuiElement{new GuiElement});
    AsyncExecutor::processDeletes();
    assert(deleted == 0);
    AsyncExecutor::processDeletes();
    assert(deleted == 1);
    AsyncExecutor::processDeletes();
    assert(deleted == 1);
    AsyncExecutor::processDeletes();
    assert(deleted == 2);
    auto *last = new GuiElement;
    AsyncExecutor::pushForDelete(last);
    AsyncExecutor::abandonDeletes();
    AsyncExecutor::processDeletes();
    AsyncExecutor::processDeletes();
    assert(deleted == 2);
    delete last;
}

static void testWindow() {
    FrameMetrics frames;
    assert(frames.snapshot().count == 0 && !frames.snapshot().p99Us);
    FrameMetrics intervals;
    assert(!intervals.snapshot().fpsTenths());
    intervals.record(0);
    assert(!intervals.snapshot().fpsTenths());
    intervals.reset();
    for (unsigned i = 0; i < 120; ++i) intervals.record(16667);
    assert(intervals.snapshot().fpsTenths() == 600);
    for (unsigned i = 0; i < 120; ++i) intervals.record(33333);
    assert(intervals.snapshot().fpsTenths() == 400);
    for (unsigned i = 0; i < 180; ++i) intervals.record(33333);
    assert(intervals.snapshot().fpsTenths() == 300);
    intervals.reset();
    assert(!intervals.snapshot().count && !intervals.snapshot().elapsedUs);
    intervals.record(20001);
    assert(intervals.snapshot().fpsTenths() == 500 && intervals.snapshot().p95Us == 20001);
    FrameMetrics ranks;
    for (unsigned i = 300; i; --i) {
        ranks.record(16665 + i);
        if (i == 300) assert(ranks.snapshot().p95Us == 16965);
    }
    auto tail = ranks.snapshot();
    assert(tail.p95Us == 16950 && tail.p99Us == 16962 && tail.overBudget == 298);
    for (int i = 0; i < 30; ++i) ranks.record(1);
    tail = ranks.snapshot();
    assert(tail.p95Us == 16920 && tail.p99Us == 16932 && tail.overBudget == 268);
    assert(tail.peakUs == 16935 && tail.slow == 0);
    assert(!frames.record(20000));
    assert(frames.record(20001));
    auto sample = frames.snapshot();
    assert(sample.meanUs == 20000 && sample.slow == 1 && sample.peakUs == 20001);
    for (unsigned i = 1; i < FrameMetrics::WINDOW; ++i) assert(!frames.record(UINT32_MAX));
    assert(frames.record(UINT32_MAX));
    sample = frames.snapshot();
    assert(sample.slow == FrameMetrics::WINDOW && sample.count == sample.slow);
    assert(sample.elapsedUs == UINT32_MAX * 300ULL && !sample.fpsTenths());
    assert(sample.p99Us == UINT32_MAX && sample.p95Us == UINT32_MAX);
    assert(sample.meanUs == UINT32_MAX && sample.peakUs == UINT32_MAX);
    for (unsigned i = 0; i < FrameMetrics::WINDOW; ++i) assert(!frames.record(8000));
    sample = frames.snapshot();
    assert(!sample.slow && sample.meanUs == 8000 && sample.peakUs == 8000);
}

static void testFiles(const std::string &tmp) {
    const auto dir = tmp + "/settings/covers";
    const auto path = dir + "/test";
    std::thread worker([&] { assert(FileIO::ensureDirectory(dir)); });
    assert(FileIO::ensureDirectory(dir + "///"));
    worker.join();
    assert(!FileIO::ensureDirectory(""));
    assert(FileIO::save(path.c_str(), "abc", 3) == 3);
    assert(!FileIO::ensureDirectory(path));
    assert(FileIO::save(path.c_str(), nullptr, 1) < 0);
    assert(FileIO::save(dir.c_str(), "", 0) < 0);
    assert(!FileIO::saveChunks(path.c_str(), [](auto writeChunk) {
        assert(writeChunk("first", 5));
        return false;
    }));
    assert(FileIO::saveChunks(path.c_str(), [](auto writeChunk) {
        return writeChunk("abc", 3) && writeChunk("123", 3);
    }));
    std::string combined;
    std::ifstream(path) >> combined;
    assert(combined == "abc123");
    assert(FileIO::save(path.c_str(), "x", 1) == 1);
    std::ifstream file(path);
    std::string text;
    file >> text;
    assert(text == "x");
    file.close();
    assert(FileIO::save(path.c_str(), "", 0) == 0);
    assert(std::ifstream(path).peek() == EOF);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    testFiles(argv[1]);
    static_assert(sizeof(cfGameIconPosVtxs) / 12 == sizeof(cfGameIconTexCoords) / 8);
    static_assert(sizeof(cfGameIconPosVtxs) % 48 == 0);
    assert(reinterpret_cast<uintptr_t>(cfGameIconPosVtxs) % 64 == 0);
    assert(reinterpret_cast<uintptr_t>(cfGameIconTexCoords) % 64 == 0);
    testSwaps();
    testLifecycle();
    testWindow();
    std::printf("Runtime PASS (shared %zu-byte icon mesh, frame window, log cooldown, thread startup and deferred deletion)\n",
                sizeof(cfGameIconPosVtxs) + sizeof(cfGameIconTexCoords));
}
