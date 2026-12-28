#pragma once

class GuiElement;

// Only the render thread queues and retires elements. During teardown
// the main thread may discard outstanding pointers after the renderer joins.
namespace AsyncExecutor {
    void pushForDelete(GuiElement *element);
    void processDeletes();
    void abandonDeletes();
} // namespace AsyncExecutor
