#pragma once

#include <atomic>
#include <cstdint>
#include <limits>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace helix_csr {
namespace concurrency {

// Sharded concurrent hash index mapping edge_id -> del_seq.
// Enables O(1) logical deletion and O(1) snapshot visibility resolution.
// Entries are ONLY removed inside RCU grace-period callbacks AFTER the physical
// edges have been compacted out of all live chunks and old chunk versions are retired.
class DelIndex {
public:
    static constexpr size_t NUM_SHARDS = 256;
    static constexpr uint64_t NOT_DELETED = std::numeric_limits<uint64_t>::max();

    DelIndex() = default;
    ~DelIndex() = default;

    DelIndex(const DelIndex&) = delete;
    DelIndex& operator=(const DelIndex&) = delete;

    // Record logical deletion of edge_id at commit sequence del_seq.
    void mark_deleted(uint64_t edge_id, uint64_t del_seq);

    // Fast path: returns true if no deletions have ever been recorded or edge_id is visible at snapshot_seq.
    bool is_visible(uint64_t edge_id, uint64_t snapshot_seq) const;

    // Return del_seq for edge_id, or NOT_DELETED if active.
    uint64_t get_del_seq(uint64_t edge_id) const;

    // Called ONLY from RCU deferred reclamation callbacks once all old chunks containing
    // these edges are unreachable by any active reader.
    size_t erase_reclaimed(const std::vector<uint64_t>& edge_ids);

    size_t size() const { return active_tombstones_.load(std::memory_order_relaxed); }
    bool empty() const { return active_tombstones_.load(std::memory_order_acquire) == 0; }

private:
    struct alignas(64) Shard {
        mutable std::shared_mutex mutex;
        std::unordered_map<uint64_t, uint64_t> map;
    };

    static size_t shard_index(uint64_t edge_id) {
        // Fibonacci / splitmix64 mixing for uniform shard distribution
        uint64_t x = edge_id * 0x9E3779B97F4A7C15ULL;
        return static_cast<size_t>((x >> 56) & (NUM_SHARDS - 1));
    }

    Shard shards_[NUM_SHARDS];
    std::atomic<size_t> active_tombstones_{0};
};

} // namespace concurrency
} // namespace helix_csr
