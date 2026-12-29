#pragma once

#include "temporal_edge.h"
#include "../concurrency/del_index.h"
#include "../concurrency/rcu_manager.h"
#include "../utils/config.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace helix_csr {
namespace storage {

// Compact PMA chunk with dual-axis [tau_min, tau_max] temporal fence metadata.
// Uses raw unique_ptr<TemporalEdge[]> with adaptive geometric growth (4 -> 16 -> 64 -> B)
// to minimize memory footprint on millions of low-degree sparse tail vertices.
struct PMAChunk {
    std::unique_ptr<TemporalEdge[]> edges;
    uint32_t cap{0};
    std::atomic<uint32_t> count{0};
    std::atomic<uint64_t> tau_min{std::numeric_limits<uint64_t>::max()};
    std::atomic<uint64_t> tau_max{0};

    explicit PMAChunk(size_t capacity = 4)
        : edges(capacity > 0 ? new TemporalEdge[capacity] : nullptr),
          cap(static_cast<uint32_t>(capacity)) {}

    size_t capacity() const { return cap; }
    size_t size() const { return count.load(std::memory_order_acquire); }

    bool try_append(const TemporalEdge& e) {
        uint32_t n = count.load(std::memory_order_relaxed);
        if (n >= cap) return false;
        edges[n] = e;
        if (n == 0) {
            tau_min.store(e.timestamp, std::memory_order_relaxed);
            tau_max.store(e.timestamp, std::memory_order_relaxed);
        } else {
            uint64_t cmin = tau_min.load(std::memory_order_relaxed);
            uint64_t cmax = tau_max.load(std::memory_order_relaxed);
            if (e.timestamp < cmin) tau_min.store(e.timestamp, std::memory_order_relaxed);
            if (e.timestamp > cmax) tau_max.store(e.timestamp, std::memory_order_relaxed);
        }
        count.store(n + 1, std::memory_order_release);
        return true;
    }

    void assign_sorted(const TemporalEdge* data, size_t n, size_t capacity) {
        size_t alloc_cap = std::max(capacity, n);
        if (alloc_cap != cap) {
            edges.reset(alloc_cap > 0 ? new TemporalEdge[alloc_cap] : nullptr);
            cap = static_cast<uint32_t>(alloc_cap);
        }
        for (size_t i = 0; i < n; ++i) edges[i] = data[i];
        if (n > 0) {
            tau_min.store(edges[0].timestamp, std::memory_order_relaxed);
            tau_max.store(edges[n - 1].timestamp, std::memory_order_relaxed);
        } else {
            tau_min.store(std::numeric_limits<uint64_t>::max(), std::memory_order_relaxed);
            tau_max.store(0, std::memory_order_relaxed);
        }
        count.store(static_cast<uint32_t>(n), std::memory_order_release);
    }
};

// Versioned directory snapshot published via atomic pointer directly inside VertexEntry.
// For single-chunk low-degree vertices (chunks.size() == 1), fence/BIT vectors remain empty
// (zero extra heap allocations!).
struct ChunkDirectory {
    std::vector<std::shared_ptr<PMAChunk>> chunks;
    std::vector<uint64_t> tau_min;  // Populated only when chunks.size() > 1
    std::vector<uint64_t> tau_max;  // Populated only when chunks.size() > 1
    std::vector<uint32_t> bit_tree; // Optional 1-indexed Fenwick tree (BIT)

    void rebuild_metadata(bool enable_bit) {
        size_t n = chunks.size();
        if (n > 1) {
            tau_min.resize(n);
            tau_max.resize(n);
            for (size_t i = 0; i < n; ++i) {
                tau_min[i] = chunks[i]->tau_min.load(std::memory_order_relaxed);
                tau_max[i] = chunks[i]->tau_max.load(std::memory_order_relaxed);
            }
        } else {
            tau_min.clear();
            tau_max.clear();
        }
        if (enable_bit && n > 0) {
            bit_tree.assign(n + 1, 0);
            for (size_t i = 0; i < n; ++i) {
                uint32_t cnt = chunks[i]->count.load(std::memory_order_relaxed);
                for (size_t idx = i + 1; idx <= n; idx += (idx & (~idx + 1))) {
                    bit_tree[idx] += cnt;
                }
            }
        } else {
            bit_tree.clear();
        }
    }
};

// Stateless utility class operating directly on VertexEntry::pma_dir (eliminates per-vertex wrapper allocation).
class ChunkedPMA {
public:
    static void insert_cold_edge(std::atomic<ChunkDirectory*>& dir_ref,
                                 const TemporalEdge& edge,
                                 const HelixConfig& config,
                                 concurrency::RCUManager& rcu,
                                 EngineStats& stats);

    static void batch_merge_cow(std::atomic<ChunkDirectory*>& dir_ref,
                                const std::vector<TemporalEdge>& sorted_incoming,
                                concurrency::DelIndex& del_index,
                                uint64_t r_min_active,
                                const HelixConfig& config,
                                concurrency::RCUManager& rcu,
                                EngineStats& stats);

    template <typename Fn>
    static void for_each_visible(const ChunkDirectory* dir,
                                 uint64_t start_ts, uint64_t end_ts, uint64_t snapshot_seq,
                                 const concurrency::DelIndex& del_index,
                                 bool enable_fence,
                                 EngineStats* stats,
                                 Fn&& fn) {
        if (!dir || dir->chunks.empty()) return;

        size_t n = dir->chunks.size();
        if (n == 1) {
            const PMAChunk* chunk = dir->chunks[0].get();
            uint32_t cnt = chunk->count.load(std::memory_order_acquire);
            if (cnt == 0) return;
            if (enable_fence) {
                uint64_t c_min = chunk->tau_min.load(std::memory_order_relaxed);
                uint64_t c_max = chunk->tau_max.load(std::memory_order_relaxed);
                if (c_max < start_ts || c_min > end_ts) {
                    if (stats) stats->fence_chunks_pruned.fetch_add(1, std::memory_order_relaxed);
                    return;
                }
            }
            if (stats) stats->fence_chunks_scanned.fetch_add(1, std::memory_order_relaxed);
            const TemporalEdge* arr = chunk->edges.get();
            for (uint32_t j = 0; j < cnt; ++j) {
                const auto& e = arr[j];
                if (e.timestamp >= start_ts && e.timestamp <= end_ts &&
                    e.seq <= snapshot_seq &&
                    del_index.is_visible(e.seq, snapshot_seq)) {
                    fn(e);
                }
            }
            return;
        }

        size_t scanned = 0;
        const bool has_dir_fences = (dir->tau_max.size() == n);
        for (size_t i = 0; i < n; ++i) {
            if (enable_fence && has_dir_fences && i + 1 < n) {
                // Fast contiguous fence check without touching chunk memory
                if (dir->tau_max[i] < start_ts || dir->tau_min[i] > end_ts) {
                    if (stats) stats->fence_chunks_pruned.fetch_add(1, std::memory_order_relaxed);
                    continue;
                }
            }
            const PMAChunk* chunk = dir->chunks[i].get();
            uint32_t cnt = chunk->count.load(std::memory_order_acquire);
            if (cnt == 0) continue;

            if (enable_fence) {
                uint64_t c_min = chunk->tau_min.load(std::memory_order_relaxed);
                uint64_t c_max = chunk->tau_max.load(std::memory_order_relaxed);
                if (c_max < start_ts || c_min > end_ts) {
                    if (stats) stats->fence_chunks_pruned.fetch_add(1, std::memory_order_relaxed);
                    continue;
                }
            }

            ++scanned;
            const TemporalEdge* arr = chunk->edges.get();
            for (uint32_t j = 0; j < cnt; ++j) {
                const auto& e = arr[j];
                if (e.timestamp >= start_ts && e.timestamp <= end_ts &&
                    e.seq <= snapshot_seq &&
                    del_index.is_visible(e.seq, snapshot_seq)) {
                    fn(e);
                }
            }
        }
        if (stats && scanned > 0) {
            stats->fence_chunks_scanned.fetch_add(scanned, std::memory_order_relaxed);
        }
    }

private:
    static size_t find_target_chunk(const ChunkDirectory* dir, uint64_t timestamp);
};

} // namespace storage
} // namespace helix_csr
