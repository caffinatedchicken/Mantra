// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

// Only publish bytes after the writer has made them readable.
class CacheProgress {
    std::mutex mutex;
    std::condition_variable changed;
    uint64_t ready = 0;
    bool ended = false;
public:
    void publish(uint64_t count, bool finished = false) {
        {
            std::lock_guard<std::mutex> guard(mutex);
            ready = count;
            ended = finished;
        }
        changed.notify_all();
    }

    template<class Stopped>
    size_t readable(uint64_t position, size_t wanted, Stopped stopped) {
        std::unique_lock<std::mutex> guard(mutex);
        while (!ended && ready < position + wanted && !stopped())
            changed.wait_for(guard, std::chrono::milliseconds(40));
        if (stopped() || position >= ready) return 0;
        return static_cast<size_t>(std::min<uint64_t>(wanted, ready - position));
    }
};
