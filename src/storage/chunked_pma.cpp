#include "chunked_pma.h"
#include <algorithm>

namespace helix_csr {
namespace storage {

size_t ChunkedPMA::find_target_chunk(const ChunkDirectory* dir, uint64_t timestamp) {
    if (!dir || dir->chunks.size() <= 1) return 0;
    auto it = std::lower_bound(dir->tau_max.begin(), dir->tau_max.end(), timestamp);
    if (it == dir->tau_max.end()) {
        return dir->chunks.size() - 1;
    }
    return static_cast<size_t>(it - dir->tau_max.begin());
}

void ChunkedPMA::insert_cold_edge(std::atomic<ChunkDirectory*>& dir_ref,
                                  const TemporalEdge& edge,
                                  const HelixConfig& config,
                                  concurrency::RCUManager& rcu,
                                  EngineStats& stats) {
    ChunkDirectory* old_dir = dir_ref.load(std::memory_order_relaxed);

    // Fast path 0: initial compact chunk creation (default cap = 4 -> 96 bytes!)
    if (!old_dir || old_dir->chunks.empty()) {
        auto* new_dir = new ChunkDirectory();
        new_dir->chunks.reserve(1);
        auto chunk = std::make_shared<PMAChunk>(config.initial_chunk_capacity);
        chunk->try_append(edge);
        new_dir->chunks.push_back(std::move(chunk));
        new_dir->rebuild_metadata(config.enable_bit_index);
        if (config.collect_detailed_stats) {
            stats.pma_cow_updates.fetch_add(1, std::memory_order_relaxed);
            stats.pma_elements_copied.fetch_add(1, std::memory_order_relaxed);
            if (config.enable_bit_index) stats.bit_updates.fetch_add(1, std::memory_order_relaxed);
        }
        dir_ref.store(new_dir, std::memory_order_release);
        if (old_dir) rcu.retire_ptr(old_dir);
        return;
    }

    // Fast path 1: O(1) zero-copy append into target chunk (when BIT is disabled)
    size_t target_idx = find_target_chunk(old_dir, edge.timestamp);
    if (!config.enable_bit_index) {
        if (old_dir->chunks[target_idx]->try_append(edge)) {
            return;
        }
    }

    // Amortized COW path: sort + geometric growth (4 -> 16 -> 64 -> B) or split
    auto* new_dir = new ChunkDirectory();
    const auto& old_chunk = old_dir->chunks[target_idx];
    uint32_t old_cnt = old_chunk->count.load(std::memory_order_relaxed);

    new_dir->chunks = old_dir->chunks;

    std::vector<TemporalEdge> merged;
    merged.reserve(old_cnt + 1);
    const TemporalEdge* raw = old_chunk->edges.get();
    merged.assign(raw, raw + old_cnt);
    merged.push_back(edge);
    std::sort(merged.begin(), merged.end(), temporal_edge_less);

    if (config.collect_detailed_stats) {
        stats.pma_cow_updates.fetch_add(1, std::memory_order_relaxed);
        stats.pma_elements_copied.fetch_add(merged.size(), std::memory_order_relaxed);
    }

    if (merged.size() > config.chunk_capacity) {
        size_t mid = merged.size() / 2;
        auto left = std::make_shared<PMAChunk>(config.chunk_capacity);
        auto right = std::make_shared<PMAChunk>(config.chunk_capacity);
        left->assign_sorted(merged.data(), mid, config.chunk_capacity);
        right->assign_sorted(merged.data() + mid, merged.size() - mid, config.chunk_capacity);

        new_dir->chunks[target_idx] = std::move(left);
        new_dir->chunks.insert(new_dir->chunks.begin() + static_cast<std::ptrdiff_t>(target_idx + 1),
                               std::move(right));
        if (config.collect_detailed_stats) {
            stats.pma_chunk_splits.fetch_add(1, std::memory_order_relaxed);
        }
    } else {
        size_t next_cap = old_chunk->capacity();
        if (merged.size() > next_cap) {
            // Geometric 4x growth: 4 -> 16 -> 64 -> 256 (bounds splits while keeping tail tiny)
            next_cap = std::min(config.chunk_capacity, std::max(next_cap * 4, merged.size()));
        }
        auto updated = std::make_shared<PMAChunk>(next_cap);
        updated->assign_sorted(merged.data(), merged.size(), next_cap);
        new_dir->chunks[target_idx] = std::move(updated);
    }

    new_dir->rebuild_metadata(config.enable_bit_index);
    if (config.collect_detailed_stats && config.enable_bit_index) {
        stats.bit_updates.fetch_add(1, std::memory_order_relaxed);
    }

    dir_ref.store(new_dir, std::memory_order_release);
    rcu.retire_ptr(old_dir);
}

void ChunkedPMA::batch_merge_cow(std::atomic<ChunkDirectory*>& dir_ref,
                                 const std::vector<TemporalEdge>& sorted_incoming,
                                 concurrency::DelIndex& del_index,
                                 uint64_t r_min_active,
                                 const HelixConfig& config,
                                 concurrency::RCUManager& rcu,
                                 EngineStats& stats) {
    ChunkDirectory* old_dir = dir_ref.load(std::memory_order_relaxed);
    bool has_deletes = !del_index.empty();

    if (sorted_incoming.empty() && (!old_dir || !has_deletes)) {
        return;
    }

    std::vector<uint64_t> reclaimed_tombstones;
    auto keep_or_reclaim = [&](const TemporalEdge& e) -> bool {
        if (!has_deletes) return true;
        uint64_t dseq = del_index.get_del_seq(e.seq);
        if (dseq != concurrency::DelIndex::NOT_DELETED && dseq < r_min_active) {
            reclaimed_tombstones.push_back(e.seq);
            return false;
        }
        return true;
    };

    auto* new_dir = new ChunkDirectory();
    size_t cap = std::max<size_t>(config.chunk_capacity, 16);
    size_t target_chunk_size = std::max<size_t>((cap * 3) / 4, 16);
    size_t copied_elems = 0;

    if (!old_dir || old_dir->chunks.empty() || has_deletes || old_dir->chunks.size() == 1) {
        std::vector<TemporalEdge> all_edges;
        size_t est = sorted_incoming.size();
        if (old_dir) {
            for (const auto& c : old_dir->chunks) est += c->count.load(std::memory_order_relaxed);
        }
        all_edges.reserve(est);
        if (old_dir) {
            for (const auto& chunk : old_dir->chunks) {
                uint32_t cnt = chunk->count.load(std::memory_order_relaxed);
                const TemporalEdge* arr = chunk->edges.get();
                for (uint32_t j = 0; j < cnt; ++j) {
                    if (keep_or_reclaim(arr[j])) all_edges.push_back(arr[j]);
                }
            }
        }
        for (const auto& e : sorted_incoming) {
            if (keep_or_reclaim(e)) all_edges.push_back(e);
        }
        std::sort(all_edges.begin(), all_edges.end(), temporal_edge_less);
        copied_elems = all_edges.size();

        size_t offset = 0;
        while (offset < all_edges.size()) {
            size_t len = std::min(target_chunk_size, all_edges.size() - offset);
            size_t alloc_cap = (all_edges.size() <= cap) ? std::max(len, config.initial_chunk_capacity) : cap;
            auto c = std::make_shared<PMAChunk>(alloc_cap);
            c->assign_sorted(all_edges.data() + offset, len, alloc_cap);
            new_dir->chunks.push_back(std::move(c));
            offset += len;
        }
    } else {
        // Scatter-gather Window-level COW for multi-chunk directories
        size_t n_chunks = old_dir->chunks.size();
        if (!sorted_incoming.empty() && sorted_incoming.front().timestamp >= old_dir->tau_max.back()) {
            new_dir->chunks = old_dir->chunks;
            std::vector<TemporalEdge> tail_buf;
            const auto& last_c = new_dir->chunks.back();
            uint32_t last_cnt = last_c->count.load(std::memory_order_relaxed);
            if (last_cnt < cap) {
                const TemporalEdge* arr = last_c->edges.get();
                tail_buf.assign(arr, arr + last_cnt);
                new_dir->chunks.pop_back();
            }
            tail_buf.insert(tail_buf.end(), sorted_incoming.begin(), sorted_incoming.end());
            std::sort(tail_buf.begin(), tail_buf.end(), temporal_edge_less);
            copied_elems = tail_buf.size();
            size_t offset = 0;
            while (offset < tail_buf.size()) {
                size_t len = std::min(target_chunk_size, tail_buf.size() - offset);
                auto c = std::make_shared<PMAChunk>(cap);
                c->assign_sorted(tail_buf.data() + offset, len, cap);
                new_dir->chunks.push_back(std::move(c));
                offset += len;
            }
        } else {
            std::vector<std::pair<size_t, std::pair<size_t, size_t>>> groups;
            size_t in_n = sorted_incoming.size();
            size_t pos = 0;
            size_t cur_c = 0;
            while (pos < in_n) {
                uint64_t ts = sorted_incoming[pos].timestamp;
                auto it = std::lower_bound(
                    old_dir->tau_max.begin() + static_cast<std::ptrdiff_t>(cur_c),
                    old_dir->tau_max.end(), ts);
                size_t cidx = (it == old_dir->tau_max.end())
                                  ? (n_chunks - 1)
                                  : static_cast<size_t>(it - old_dir->tau_max.begin());
                size_t end_pos = pos + 1;
                uint64_t c_bound = old_dir->tau_max[cidx];
                if (cidx == n_chunks - 1) {
                    end_pos = in_n;
                } else {
                    while (end_pos < in_n && sorted_incoming[end_pos].timestamp <= c_bound) {
                        ++end_pos;
                    }
                }
                groups.push_back({cidx, {pos, end_pos}});
                pos = end_pos;
                cur_c = cidx;
            }

            new_dir->chunks.reserve(n_chunks + groups.size() + 2);
            size_t next_old = 0;
            for (const auto& grp : groups) {
                size_t cidx = grp.first;
                size_t b = grp.second.first;
                size_t e = grp.second.second;
                while (next_old < cidx) {
                    new_dir->chunks.push_back(old_dir->chunks[next_old++]);
                }
                const auto& oc = old_dir->chunks[cidx];
                uint32_t oc_cnt = oc->count.load(std::memory_order_relaxed);
                std::vector<TemporalEdge> buf;
                buf.reserve(oc_cnt + (e - b));
                const TemporalEdge* arr = oc->edges.get();
                buf.assign(arr, arr + oc_cnt);
                buf.insert(buf.end(),
                           sorted_incoming.begin() + static_cast<std::ptrdiff_t>(b),
                           sorted_incoming.begin() + static_cast<std::ptrdiff_t>(e));
                std::sort(buf.begin(), buf.end(), temporal_edge_less);
                copied_elems += buf.size();

                if (buf.size() <= cap) {
                    auto nc = std::make_shared<PMAChunk>(cap);
                    nc->assign_sorted(buf.data(), buf.size(), cap);
                    new_dir->chunks.push_back(std::move(nc));
                } else {
                    size_t off = 0;
                    while (off < buf.size()) {
                        size_t len = std::min(target_chunk_size, buf.size() - off);
                        auto nc = std::make_shared<PMAChunk>(cap);
                        nc->assign_sorted(buf.data() + off, len, cap);
                        new_dir->chunks.push_back(std::move(nc));
                        off += len;
                    }
                }
                next_old = cidx + 1;
            }
            while (next_old < n_chunks) {
                new_dir->chunks.push_back(old_dir->chunks[next_old++]);
            }
        }
    }

    new_dir->rebuild_metadata(config.enable_bit_index);

    if (config.collect_detailed_stats) {
        stats.pma_cow_updates.fetch_add(1, std::memory_order_relaxed);
        stats.pma_elements_copied.fetch_add(copied_elems, std::memory_order_relaxed);
    }
    if (!reclaimed_tombstones.empty()) {
        stats.bg_compacted_tombstones.fetch_add(reclaimed_tombstones.size(), std::memory_order_relaxed);
    }

    dir_ref.store(new_dir, std::memory_order_release);

    if (old_dir || !reclaimed_tombstones.empty()) {
        rcu.call_rcu([old_dir, tombstones = std::move(reclaimed_tombstones),
                      &del_index, &stats]() {
            if (!tombstones.empty()) {
                size_t erased = del_index.erase_reclaimed(tombstones);
                stats.del_index_reclaimed.fetch_add(erased, std::memory_order_relaxed);
            }
            delete old_dir;
        });
    }
}

} // namespace storage
} // namespace helix_csr
