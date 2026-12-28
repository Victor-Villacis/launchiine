#include "AsyncExecutor.h"
#include "utils/logger.h"
#include <cstdint>
#include <deque>
#include <gui/GuiElement.h>

namespace {
    struct PendingDelete {
        GuiElement *element;
        uint32_t frame;
    };
    std::deque<PendingDelete> pending;
    uint32_t frame = 0;
} // namespace

void AsyncExecutor::pushForDelete(GuiElement *element) {
    if (element) pending.push_back({element, frame});
}

void AsyncExecutor::processDeletes() {
    ++frame;
    // The GPU may still reference the previous frame. Pop before destruction
    // because a widget's destructor can enqueue its own images and sounds.
    while (!pending.empty() && frame - pending.front().frame >= 2) {
        auto *element = pending.front().element;
        pending.pop_front();
        delete element;
    }
}

void AsyncExecutor::abandonDeletes() {
    // At process exit, GUI destructors may depend on the stopped sound thread
    // or released graphics heaps. Leave these objects to process teardown.
    if (!pending.empty()) {
        DEBUG_FUNCTION_LINE("Leaving %d GUI objects to the process", (int) pending.size());
        pending.clear();
    }
}
