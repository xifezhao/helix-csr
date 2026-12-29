#pragma once

#include "../concurrency/background_merger.h"
#include "../concurrency/del_index.h"
#include "../concurrency/rcu_manager.h"
#include "../storage/temporal_edge.h"
#include "../utils/config.h"
#include "hysteresis_router.h"
#include "vertex_dir.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

namespace helix_csr {

struct Edge {
    uint64_t edge_id;
    uint32_t dst;
    uint64_t timestamp;
    float weight;
};

class HelixEngine {
public:
    explicit HelixEngine(size_t max_vertices, HelixConfig config = HelixConfig{});
    ~HelixEngine();

    HelixEngine(const HelixEngine&) = delete;
    HelixEngine& operator=(const HelixEngine&) = delete;

    // =========================================================
    // Write API (Ingestion & Logical Deletion)
    // =========================================================

    // Insert a temporal edge and return its unique edge_id.
    uint64_t insert_edge(uint32_t src, uint32_t dst, uint64_t timestamp, float weight = 1.0f);

    // Logically delete an edge via O(1) DelIndex insertion.
    void delete_edge(uint32_t src, uint64_t edge_id);

    // =========================================================
    // Read API (Zero-Wait Lock-Free Snapshot Isolation)
    // =========================================================

    std::vector<Edge> get_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts) const;

    // Query at an explicit snapshot sequence r (for deterministic MVCC/snapshot verification).
    std::vector<Edge> get_temporal_edges_at(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                                            uint64_t snapshot_seq) const;

    // Zero-allocation callback scan under an already-acquired RCU snapshot.
    // Ordering invariant: Background merger ALWAYS publishes new Tier-1 ChunkDirectory
    // BEFORE unlinking closed Tier-2 MicroLog segments. Therefore, readers ALWAYS
    // traverse Tier-2 MicroLog BEFORE loading Tier-1 ChunkDirectory (reverse order),
    // guaranteeing zero missed edges under lock-free concurrency.
    template <typename Fn>
    void for_each_edge_in_snapshot(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                                   uint64_t snapshot_seq, Fn&& fn) const {
        if (src >= max_vertices_) return;

        // Step 1: Load Tier-2 MicroLog chain FIRST
        const auto* log = vdir_->get_micro_log(src);
        bool has_closed_segments = (log != nullptr && log->next.load(std::memory_order_acquire) != nullptr);

        if (!has_closed_segments) {
            if (log != nullptr) {
                log->for_each_visible(start_ts, end_ts, snapshot_seq, del_index_,
                                      config_.enable_temporal_fence, fn);
            }
            // Acquire fence ensures Tier-1 load happens strictly after Tier-2 traversal
            std::atomic_thread_fence(std::memory_order_acquire);
            const auto* dir = vdir_->get_pma_dir(src);
            if (dir != nullptr) {
                storage::ChunkedPMA::for_each_visible(
                    dir, start_ts, end_ts, snapshot_seq, del_index_,
                    config_.enable_temporal_fence,
                    config_.collect_detailed_stats ? &stats_ : nullptr, fn);
            }
            return;
        }

        // Closed segments present: deduplicate by unique edge seq across Tier-2 and Tier-1
        std::unordered_set<uint64_t> seen;
        auto emit = [&](const storage::TemporalEdge& e) {
            if (seen.insert(e.seq).second) {
                fn(e);
            }
        };
        while (log != nullptr) {
            log->for_each_visible(start_ts, end_ts, snapshot_seq, del_index_,
                                  config_.enable_temporal_fence, emit);
            log = log->next.load(std::memory_order_acquire);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        const auto* dir = vdir_->get_pma_dir(src);
        if (dir != nullptr) {
            storage::ChunkedPMA::for_each_visible(
                dir, start_ts, end_ts, snapshot_seq, del_index_,
                config_.enable_temporal_fence,
                config_.collect_detailed_stats ? &stats_ : nullptr, emit);
        }
    }

    // Graph analytics under consistent snapshot isolation
    size_t bfs(uint32_t start_vid, uint64_t start_ts, uint64_t end_ts) const;
    size_t sssp(uint32_t start_vid, uint64_t start_ts, uint64_t end_ts,
                std::vector<double>* dist_out = nullptr) const;
    size_t two_hop_temporal_count(uint32_t start_vid, uint64_t start_ts, uint64_t end_ts) const;

    // =========================================================
    // Lifecycle, Maintenance & Diagnostics
    // =========================================================
    void start_background_workers();
    void stop();
    void wait_background_idle() { if (merger_ && merger_->is_running()) merger_->wait_idle(); }
    void flush_all();
    void compact_vertex(uint32_t vid, bool include_active_log = false);
    size_t reclaim_rcu() { return rcu_.try_reclaim(); }

    uint64_t current_seq() const { return global_seq_.load(std::memory_order_acquire); }
    size_t max_vertices() const { return max_vertices_; }
    const HelixConfig& config() const { return config_; }
    const EngineStats& stats() const { return stats_; }
    void reset_stats() { stats_.reset(); }
    size_t del_index_size() const { return del_index_.size(); }
    uint32_t get_degree(uint32_t vid) const { return vid < max_vertices_ ? vdir_->get_degree(vid) : 0; }

    // Expose RCU manager for explicit reader-pinning in snapshot consistency tests
    concurrency::RCUManager& rcu_manager() { return rcu_; }

private:
    static constexpr uint64_t BUCKET_SHIFT = 18; // 262,144 global updates per logical EWMA bucket

    void merge_vertex_logs(uint32_t vid, bool include_active_log);

    size_t max_vertices_;
    HelixConfig config_;

    std::unique_ptr<VertexDirectory> vdir_;
    std::unique_ptr<HysteresisRouter> router_;
    mutable concurrency::RCUManager rcu_;
    concurrency::DelIndex del_index_;
    std::unique_ptr<concurrency::BackgroundMerger> merger_;

    std::atomic<uint64_t> global_seq_{0};
    mutable EngineStats stats_;
};

} // namespace helix_csr
