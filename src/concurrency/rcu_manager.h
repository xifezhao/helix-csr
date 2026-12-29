#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <mutex>
#include <vector>

namespace helix_csr {
namespace concurrency {

// Epoch-Based Reclamation (EBR) manager with active-reader snapshot watermark tracking.
// Supports both memory reclamation and epoch-coupled deferred DelIndex tombstone cleanup
// (resolving snapshot consistency races during concurrent compaction).
class RCUManager {
public:
    static constexpr size_t MAX_READER_SLOTS = 256;
    static constexpr uint64_t INACTIVE_EPOCH = std::numeric_limits<uint64_t>::max();
    static constexpr uint64_t INACTIVE_SEQ   = std::numeric_limits<uint64_t>::max();

    struct alignas(64) ReaderSlot {
        std::atomic<bool> in_use{false};
        std::atomic<uint64_t> epoch{INACTIVE_EPOCH};
        std::atomic<uint64_t> snapshot_seq{INACTIVE_SEQ};
    };

    class ReadGuard {
    public:
        ReadGuard(RCUManager& mgr, uint64_t snapshot_seq)
            : mgr_(&mgr), slot_idx_(mgr.read_lock(snapshot_seq)) {}
        ~ReadGuard() {
            if (mgr_ != nullptr) {
                mgr_->read_unlock(slot_idx_);
            }
        }
        ReadGuard(const ReadGuard&) = delete;
        ReadGuard& operator=(const ReadGuard&) = delete;
        ReadGuard(ReadGuard&& other) noexcept
            : mgr_(other.mgr_), slot_idx_(other.slot_idx_) {
            other.mgr_ = nullptr;
        }

    private:
        RCUManager* mgr_;
        size_t slot_idx_;
    };

    RCUManager();
    ~RCUManager();

    RCUManager(const RCUManager&) = delete;
    RCUManager& operator=(const RCUManager&) = delete;

    // Enter zero-wait RCU read-side critical section for a given snapshot sequence r.
    size_t read_lock(uint64_t snapshot_seq);
    void read_unlock(size_t slot_idx);

    // Compute the global visibility watermark r_min^active across all active readers.
    // If no readers are currently active, returns current_global_seq.
    uint64_t min_active_snapshot(uint64_t current_global_seq) const;

    // Schedule an arbitrary callback (e.g., freeing old chunks + erasing tombstones from DelIndex)
    // to execute ONLY after all readers that entered before this call have exited.
    void call_rcu(std::function<void()> callback);

    template <typename T>
    void retire_ptr(T* ptr) {
        if (!ptr) return;
        call_rcu([ptr]() { delete ptr; });
    }

    // Advance epoch and execute callbacks whose grace period has elapsed.
    size_t try_reclaim();

    // Force-reclaim all pending callbacks (call only when no concurrent readers exist, e.g., destructor).
    void drain_all();

    size_t pending_count() const;

private:
    struct RetiredItem {
        uint64_t retire_epoch;
        std::function<void()> callback;
    };

    size_t acquire_slot();

    std::atomic<uint64_t> global_epoch_{1};
    ReaderSlot slots_[MAX_READER_SLOTS];

    mutable std::mutex queue_mutex_;
    std::deque<RetiredItem> retired_queue_;
};

} // namespace concurrency
} // namespace helix_csr
