#include "rcu_manager.h"
#include <algorithm>
#include <thread>

namespace helix_csr {
namespace concurrency {

RCUManager::RCUManager() = default;

RCUManager::~RCUManager() {
    drain_all();
}

size_t RCUManager::acquire_slot() {
    // Hash thread id for low-contention starting probe
    size_t start = std::hash<std::thread::id>{}(std::this_thread::get_id()) % MAX_READER_SLOTS;
    while (true) {
        for (size_t i = 0; i < MAX_READER_SLOTS; ++i) {
            size_t idx = (start + i) % MAX_READER_SLOTS;
            bool expected = false;
            if (slots_[idx].in_use.compare_exchange_strong(
                    expected, true, std::memory_order_acquire, std::memory_order_relaxed)) {
                return idx;
            }
        }
        std::this_thread::yield();
    }
}

size_t RCUManager::read_lock(uint64_t snapshot_seq) {
    size_t idx = acquire_slot();
    // Publish snapshot_seq and current global_epoch with seq_cst fence so reclaimers
    // scanning slots_ are guaranteed to observe this reader before advancing grace period.
    slots_[idx].snapshot_seq.store(snapshot_seq, std::memory_order_relaxed);
    uint64_t ep = global_epoch_.load(std::memory_order_acquire);
    slots_[idx].epoch.store(ep, std::memory_order_seq_cst);
    return idx;
}

void RCUManager::read_unlock(size_t slot_idx) {
    slots_[slot_idx].epoch.store(INACTIVE_EPOCH, std::memory_order_release);
    slots_[slot_idx].snapshot_seq.store(INACTIVE_SEQ, std::memory_order_release);
    slots_[slot_idx].in_use.store(false, std::memory_order_release);
}

uint64_t RCUManager::min_active_snapshot(uint64_t current_global_seq) const {
    uint64_t min_seq = current_global_seq;
    for (size_t i = 0; i < MAX_READER_SLOTS; ++i) {
        if (slots_[i].in_use.load(std::memory_order_acquire)) {
            uint64_t s = slots_[i].snapshot_seq.load(std::memory_order_acquire);
            if (s < min_seq) {
                min_seq = s;
            }
        }
    }
    return min_seq;
}

void RCUManager::call_rcu(std::function<void()> callback) {
    if (!callback) return;
    // Advance epoch on retire so readers entering after this point observe a newer epoch.
    uint64_t retire_ep = global_epoch_.fetch_add(1, std::memory_order_seq_cst);
    bool should_reclaim = false;
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        retired_queue_.push_back(RetiredItem{retire_ep, std::move(callback)});
        should_reclaim = (retired_queue_.size() >= 1024);
    }
    if (should_reclaim) {
        try_reclaim();
    }
}

size_t RCUManager::try_reclaim() {
    // Full fence ensures we observe all readers that entered before we read min_epoch.
    std::atomic_thread_fence(std::memory_order_seq_cst);
    uint64_t min_reader_epoch = global_epoch_.load(std::memory_order_acquire);

    for (size_t i = 0; i < MAX_READER_SLOTS; ++i) {
        if (slots_[i].in_use.load(std::memory_order_acquire)) {
            uint64_t ep = slots_[i].epoch.load(std::memory_order_acquire);
            if (ep < min_reader_epoch) {
                min_reader_epoch = ep;
            }
        }
    }

    // Extract callbacks whose retire_epoch < min_reader_epoch (safe: no active reader
    // can possibly hold pointers published at or before retire_epoch).
    std::vector<std::function<void()>> ready;
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        while (!retired_queue_.empty() && retired_queue_.front().retire_epoch < min_reader_epoch) {
            ready.push_back(std::move(retired_queue_.front().callback));
            retired_queue_.pop_front();
        }
    }

    for (auto& cb : ready) {
        cb();
    }
    return ready.size();
}

void RCUManager::drain_all() {
    std::vector<std::function<void()>> all;
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        while (!retired_queue_.empty()) {
            all.push_back(std::move(retired_queue_.front().callback));
            retired_queue_.pop_front();
        }
    }
    for (auto& cb : all) {
        cb();
    }
}

size_t RCUManager::pending_count() const {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    return retired_queue_.size();
}

} // namespace concurrency
} // namespace helix_csr
