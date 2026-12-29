#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace helix_csr {
namespace concurrency {

// Multi-threaded background worker pool for asynchronous Tier-2 -> Tier-1 COW merges
// and periodic RCU epoch reclamation.
class BackgroundMerger {
public:
    using MergeTaskFn = std::function<void(uint32_t vid)>;
    using ReclaimFn   = std::function<void()>;

    BackgroundMerger(size_t num_threads, MergeTaskFn merge_fn, ReclaimFn reclaim_fn);
    ~BackgroundMerger();

    BackgroundMerger(const BackgroundMerger&) = delete;
    BackgroundMerger& operator=(const BackgroundMerger&) = delete;

    void start();
    void stop();
    void enqueue(uint32_t vid);
    void wait_idle();

    bool is_running() const { return running_.load(std::memory_order_acquire); }

private:
    void worker_loop(size_t worker_id);

    size_t num_threads_;
    MergeTaskFn merge_fn_;
    ReclaimFn reclaim_fn_;

    std::atomic<bool> running_{false};
    std::atomic<size_t> active_tasks_{0};

    std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable idle_cv_;
    std::deque<uint32_t> queue_;
    std::vector<std::thread> workers_;
};

} // namespace concurrency
} // namespace helix_csr
