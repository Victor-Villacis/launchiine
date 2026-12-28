#pragma once

#include "GameDb.h"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <list>
#include <set>

// Shared by the renderer and one worker under GameDb's snapshot lock.
// Only the worker takes requests. It publishes each result before taking another.
// Keep all file and network access outside the lock.
class CoverQueue {
public:
    using Image = std::shared_ptr<const GameDb::Cover>;

    struct Request {
        GameDb::CoverState state;
        bool wakeWorker;
    };

    // A grid thumbnail must never replace the selected title's request.
    Image peek(const std::string &key) {
        auto it = find(key);
        return it == ready.end() ? nullptr : it->second;
    }

    Request request(const std::string &key, Image &out) {
        // Even a cache hit supersedes an older queued selection. Otherwise a
        // stale request can stall the current page behind a network timeout.
        bool changed = key != requested;
        if (changed) {
            requested = key;
        }
        if (key.empty() || missing.count(key)) {
            return {GameDb::CoverState::None, false};
        }
        auto hit = find(key);
        if (hit != ready.end()) {
            out = hit->second;
            // Touch the entry without copying its key or reallocating a node.
            ready.splice(ready.end(), ready, hit);
            return {GameDb::CoverState::Ready, false};
        }
        return {GameDb::CoverState::Pending, changed};
    }

    void prefetch(const std::vector<std::string> &keys) {
        // Promote hits before the worker fills gaps. A previously visited
        // page can otherwise age out behind its newly loaded neighbors.
        // First keys in the window have the highest priority.
        auto promote = [this](const std::string &key) {
            auto it = find(key);
            if (it != ready.end()) ready.splice(ready.end(), ready, it);
        };
        for (auto it = keys.rbegin(); it != keys.rend(); ++it) promote(*it);
        if (!requested.empty()) promote(requested);
        upcoming.assign(keys.begin(), keys.end());
    }

    // The TV selection takes priority. Skip duplicates and any results which
    // arrived while the renderer was replacing its window of nearby pages.
    std::string takeNext() {
        if (needed(requested)) {
            return requested;
        }
        while (!upcoming.empty()) {
            // Keep the job pending until publish. A newly selected cover can
            // interrupt its transfer, or a page change can replace the queue.
            if (needed(upcoming.front())) return upcoming.front();
            upcoming.pop_front();
        }
        return {};
    }

    void publish(const std::string &key, Image image) {
        if (!image) {
            missing.insert(key);
            return;
        }
        ready.emplace_back(key, std::move(image));
        if (ready.size() > CAPACITY) {
            ready.pop_front();
        }
    }

    // The same installed key can resolve to a different catalog ID on refresh.
    void invalidate(const std::string &key) {
        missing.erase(key);
        auto it = find(key);
        if (it != ready.end()) {
            ready.erase(it);
        }
    }

    void retryMissing() {
        missing.clear();
    }

private:
    // Room for the selected page and both adjacent pages (3 x 15 covers).
    static constexpr size_t CAPACITY = 48;
    using Cache                      = std::list<std::pair<std::string, Image>>;

    Cache::iterator find(const std::string &key) {
        return std::find_if(ready.begin(), ready.end(), [&](const auto &item) { return item.first == key; });
    }

    bool needed(const std::string &key) {
        return !key.empty() && !missing.count(key) && find(key) == ready.end();
    }

    Cache ready;
    std::set<std::string> missing;
    std::string requested;
    std::deque<std::string> upcoming;
};
