#pragma once

#include "temporal_edge.h"
#include "../concurrency/del_index.h"
#include "../utils/config.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace helix_csr {
namespace storage {

enum class LogState : uint8_t {
    ACTIVE = 0,
    CLOSED = 1
};

// Tier-2 append-only micro-log segment for absorbing bursty/irregular updates in O(1).
// Maintains atomic [tau_min, tau_max] temporal fence metadata for fast range pruning.
class MicroLog {
public:
    static constexpr size_t DEFAULT_CAPACITY = 128;

    explicit MicroLog(size_t capacity = DEFAULT_CAPACITY);
    ~MicroLog() = default;

    MicroLog(const MicroLog&) = delete;
    MicroLog& operator=(const MicroLog&) = delete;

    // Called under per-vertex write_lock. Returns false if full or closed.
    bool append(const TemporalEdge& edge);

    void seal();
    bool is_full() const;
    size_t capacity() const { return capacity_; }
    size_t get_readable_size() const { return current_size_.load(std::memory_order_acquire); }
    const TemporalEdge* get_edges() const { return edges_.data(); }
    LogState get_state() const { return state_.load(std::memory_order_acquire); }

    uint64_t tau_min() const { return tau_min_.load(std::memory_order_acquire); }
    uint64_t tau_max() const { return tau_max_.load(std::memory_order_acquire); }

    // Lock-free snapshot scan within [start_ts, end_ts] at snapshot_seq.
    void scan_snapshot(uint64_t start_ts, uint64_t end_ts, uint64_t snapshot_seq,
                       const concurrency::DelIndex& del_index,
                       std::vector<TemporalEdge>& results,
                       bool enable_fence) const;

    template <typename Fn>
    void for_each_visible(uint64_t start_ts, uint64_t end_ts, uint64_t snapshot_seq,
                          const concurrency::DelIndex& del_index,
                          bool enable_fence, Fn&& fn) const {
        size_t sz = current_size_.load(std::memory_order_acquire);
        if (sz == 0) return;
        if (enable_fence && state_.load(std::memory_order_acquire) == LogState::CLOSED) {
            if (tau_max_.load(std::memory_order_acquire) < start_ts ||
                tau_min_.load(std::memory_order_acquire) > end_ts) {
                return;
            }
        }
        for (size_t i = 0; i < sz; ++i) {
            const auto& e = edges_[i];
            if (e.timestamp >= start_ts && e.timestamp <= end_ts &&
                e.seq <= snapshot_seq &&
                del_index.is_visible(e.seq, snapshot_seq)) {
                fn(e);
            }
        }
    }

    // Singly-linked chain of older CLOSED segments awaiting background merge.
    std::atomic<MicroLog*> next{nullptr};

private:
    std::vector<TemporalEdge> edges_;
    size_t capacity_;
    std::atomic<size_t> current_size_{0};
    std::atomic<LogState> state_{LogState::ACTIVE};
    std::atomic<uint64_t> tau_min_{std::numeric_limits<uint64_t>::max()};
    std::atomic<uint64_t> tau_max_{0};
};

} // namespace storage
} // namespace helix_csr
