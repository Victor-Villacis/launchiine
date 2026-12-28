#pragma once

#include "game/GameDb.h"
#include <memory>
#include <new>

// One attempt per pixel buffer, shared by the TV preview and thumbnail pages.
// Never pin a decoded cover or retry an allocation on every frame.
class CoverUpload {
public:
    void reset() { source.reset(); }
    bool expired() const { return source.expired(); }

    template<class Upload>
    bool attempt(const std::shared_ptr<const GameDb::Cover> &pixels, Upload upload) {
        if (!pixels || source.lock() == pixels) return false;
        source = pixels;
        try {
            upload(*pixels);
        } catch (const std::bad_alloc &) {
            // Keep the icon. A new buffer or a fresh selection permits another try.
        }
        return true; // A failed attempt also consumes the frame's upload budget.
    }

private:
    std::weak_ptr<const GameDb::Cover> source;
};
