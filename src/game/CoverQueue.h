#pragma once

#include "GameDb.h"

#include <chrono>
#include <cstddef>
#include <deque>
#include <iterator>
#include <list>
#include <map>
#include <unordered_map>

// Shared by the renderer and one worker under GameDb's snapshot lock.
// Only the worker takes requests. It publishes each result before taking another.
// Keep all file and network access outside the lock.
class CoverQueue {
public:
    // The index holds list iterators. Moving transfers the nodes, copying would alias them.
    CoverQueue()              = default;
    CoverQueue(CoverQueue &&) = default;
    CoverQueue &operator=(CoverQueue &&) = default;

    using Clock = std::chrono::steady_clock;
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
        if (key.empty()) {
            out.reset();
            return {GameDb::CoverState::None, false};
        }
        auto hit = find(key);
        if (hit != ready.end()) {
            out = hit->second;
            // Touch the entry without copying its key or reallocating a node.
            ready.splice(ready.end(), ready, hit);
            return {GameDb::CoverState::Ready, false};
        }
        out.reset();
        auto miss = missing.find(key);
        if (miss != missing.end()) {
            if (!expired(miss->second)) return {GameDb::CoverState::None, false};
            missing.erase(miss);
            changed = true; // Wake even when reselecting the same title after a network outage.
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

    void publish(const std::string &key, Image image, Clock::time_point retry = Clock::time_point::max()) {
        if (key.empty()) return;
        auto hit = find(key);
        if (!image) {
            if (hit == ready.end()) missing[key] = retry;
            return;
        }
        missing.erase(key);
        if (hit != ready.end()) {
            hit->second = std::move(image);
            ready.splice(ready.end(), ready, hit);
            return;
        }
        ready.emplace_back(key, std::move(image));
        index.emplace(key, std::prev(ready.end()));
        if (ready.size() > CAPACITY) {
            index.erase(ready.front().first);
            ready.pop_front();
        }
    }

    // The same installed key can resolve to a different catalog ID on refresh.
    void invalidate(const std::string &key) {
        missing.erase(key);
        auto it = find(key);
        if (it != ready.end()) {
            index.erase(key);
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
        auto hit = index.find(key);
        return hit == index.end() ? ready.end() : hit->second;
    }

    static bool expired(Clock::time_point deadline) {
        return deadline != Clock::time_point::max() && Clock::now() >= deadline;
    }

    bool needed(const std::string &key) {
        if (key.empty() || find(key) != ready.end()) return false;
        auto miss = missing.find(key);
        return miss == missing.end() || expired(miss->second);
    }

    Cache ready;
    std::unordered_map<std::string, Cache::iterator> index;
    std::map<std::string, Clock::time_point> missing;
    std::string requested;
    std::deque<std::string> upcoming;
};
