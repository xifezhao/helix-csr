#include "background_merger.h"
#include <chrono>

namespace helix_csr {
namespace concurrency {

BackgroundMerger::BackgroundMerger(size_t num_threads, MergeTaskFn merge_fn, ReclaimFn reclaim_fn)
    : num_threads_(num_threads == 0 ? 1 : num_threads),
      merge_fn_(std::move(merge_fn)),
      reclaim_fn_(std::move(reclaim_fn)) {}

BackgroundMerger::~BackgroundMerger() {
    stop();
}

void BackgroundMerger::start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return;
    }
    workers_.reserve(num_threads_);
    for (size_t i = 0; i < num_threads_; ++i) {
        workers_.emplace_back(&BackgroundMerger::worker_loop, this, i);
    }
}

void BackgroundMerger::stop() {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
        return;
    }
    cv_.notify_all();
    for (auto& t : workers_) {
        if (t.joinable()) {
            t.join();
        }
    }
    workers_.clear();
}

void BackgroundMerger::enqueue(uint32_t vid) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back(vid);
    }
    cv_.notify_one();
}

void BackgroundMerger::wait_idle() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_cv_.wait(lock, [this]() {
        return queue_.empty() && active_tasks_.load(std::memory_order_acquire) == 0;
    });
}

void BackgroundMerger::worker_loop(size_t worker_id) {
    while (true) {
        uint32_t vid = 0;
        bool has_task = false;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait_for(lock, std::chrono::milliseconds(5), [this]() {
                return !running_.load(std::memory_order_acquire) || !queue_.empty();
            });
            if (!queue_.empty()) {
                vid = queue_.front();
                queue_.pop_front();
                active_tasks_.fetch_add(1, std::memory_order_acq_rel);
                has_task = true;
            } else if (!running_.load(std::memory_order_acquire)) {
                break;
            }
        }

        if (has_task) {
            if (merge_fn_) {
                merge_fn_(vid);
            }
            active_tasks_.fetch_sub(1, std::memory_order_acq_rel);
            std::lock_guard<std::mutex> lock(mutex_);
            if (queue_.empty() && active_tasks_.load(std::memory_order_acquire) == 0) {
                idle_cv_.notify_all();
            }
        }

        // Worker 0 periodically advances RCU reclamation
        if (worker_id == 0 && reclaim_fn_) {
            reclaim_fn_();
        }
    }
}

} // namespace concurrency
} // namespace helix_csr
