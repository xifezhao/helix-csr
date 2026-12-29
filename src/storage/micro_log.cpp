#include "micro_log.h"

namespace helix_csr {
namespace storage {

MicroLog::MicroLog(size_t capacity)
    : edges_(capacity), capacity_(capacity) {}

bool MicroLog::append(const TemporalEdge& edge) {
    if (state_.load(std::memory_order_relaxed) != LogState::ACTIVE) {
        return false;
    }
    size_t idx = current_size_.load(std::memory_order_relaxed);
    if (idx >= capacity_) {
        return false;
    }

    edges_[idx] = edge;

    uint64_t cur_min = tau_min_.load(std::memory_order_relaxed);
    if (edge.timestamp < cur_min) {
        tau_min_.store(edge.timestamp, std::memory_order_relaxed);
    }
    uint64_t cur_max = tau_max_.load(std::memory_order_relaxed);
    if (edge.timestamp > cur_max) {
        tau_max_.store(edge.timestamp, std::memory_order_relaxed);
    }

    // Release store publishes both edge payload and updated fence bounds to lock-free readers.
    current_size_.store(idx + 1, std::memory_order_release);
    return true;
}

void MicroLog::seal() {
    state_.store(LogState::CLOSED, std::memory_order_release);
}

bool MicroLog::is_full() const {
    return current_size_.load(std::memory_order_acquire) >= capacity_;
}

void MicroLog::scan_snapshot(uint64_t start_ts, uint64_t end_ts, uint64_t snapshot_seq,
                             const concurrency::DelIndex& del_index,
                             std::vector<TemporalEdge>& results,
                             bool enable_fence) const {
    for_each_visible(start_ts, end_ts, snapshot_seq, del_index, enable_fence,
                     [&results](const TemporalEdge& e) { results.push_back(e); });
}

} // namespace storage
} // namespace helix_csr
