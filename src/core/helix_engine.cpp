#include "helix_engine.h"
#include <algorithm>
#include <limits>
#include <queue>

namespace helix_csr {

HelixEngine::HelixEngine(size_t max_vertices, HelixConfig config)
    : max_vertices_(max_vertices),
      config_(config),
      vdir_(std::make_unique<VertexDirectory>(max_vertices)),
      router_(std::make_unique<HysteresisRouter>(config_)) {
    merger_ = std::make_unique<concurrency::BackgroundMerger>(
        config_.num_merger_threads,
        [this](uint32_t vid) { merge_vertex_logs(vid, false); },
        [this]() { rcu_.try_reclaim(); });
}

HelixEngine::~HelixEngine() {
    stop();
    rcu_.drain_all();
}

void HelixEngine::start_background_workers() {
    merger_->start();
}

void HelixEngine::stop() {
    if (merger_) {
        merger_->stop();
    }
}

uint64_t HelixEngine::insert_edge(uint32_t src, uint32_t dst, uint64_t timestamp, float weight) {
    if (src >= max_vertices_) return 0;

    // Thread-local batched sequence allocation (eliminates global cache-line bouncing).
    // The globally unique monotonic seq directly serves as edge_id.
    constexpr uint64_t SEQ_BATCH = 64;
    struct LocalSeqCache {
        const HelixEngine* owner = nullptr;
        uint64_t seq_cur = 0;
        uint64_t seq_end = 0;
    };
    thread_local LocalSeqCache tls;
    if (tls.owner != this || tls.seq_cur >= tls.seq_end) {
        tls.owner = this;
        tls.seq_cur = global_seq_.fetch_add(SEQ_BATCH, std::memory_order_acq_rel) + 1;
        tls.seq_end = tls.seq_cur + SEQ_BATCH;
    }
    uint64_t seq = tls.seq_cur++;
    uint32_t bucket = static_cast<uint32_t>(seq >> BUCKET_SHIFT);

    storage::TemporalEdge edge{seq, timestamp, dst, weight};
    VertexEntry& ent = vdir_->entry(src);

    bool trigger_merge = false;
    {
        utils::SpinLockGuard guard(ent.write_lock, config_.collect_detailed_stats,
                                   stats_.lock_contention_spins, stats_.lock_wait_ns);

        StorageTier tier = router_->route(ent, bucket, stats_);
        ent.degree.fetch_add(1, std::memory_order_relaxed);

        if (tier == StorageTier::TIER2_HOT) {
            storage::MicroLog* log = ent.log_head.load(std::memory_order_relaxed);
            if (log == nullptr) {
                log = new storage::MicroLog(config_.micro_log_capacity);
                log->append(edge);
                ent.log_head.store(log, std::memory_order_release);
            } else if (!log->append(edge)) {
                // Current active segment is full: seal and prepend a new active segment.
                log->seal();
                auto* new_log = new storage::MicroLog(config_.micro_log_capacity);
                new_log->append(edge);
                new_log->next.store(log, std::memory_order_release);
                ent.log_head.store(new_log, std::memory_order_release);

                uint16_t closed = ent.closed_segments.fetch_add(1, std::memory_order_relaxed) + 1;
                if (closed >= config_.merge_batch_threshold && merger_->is_running()) {
                    bool expected = false;
                    if (ent.merge_scheduled.compare_exchange_strong(
                            expected, true, std::memory_order_acq_rel)) {
                        trigger_merge = true;
                    }
                }
            }
        } else {
            storage::ChunkedPMA::insert_cold_edge(ent.pma_dir, edge, config_, rcu_, stats_);
        }
    }

    stats_.total_inserts.fetch_add(1, std::memory_order_relaxed);

    if (trigger_merge) {
        merger_->enqueue(src);
    }
    return seq;
}

void HelixEngine::delete_edge(uint32_t src, uint64_t edge_id) {
    if (src >= max_vertices_) return;
    uint64_t del_seq = global_seq_.fetch_add(1, std::memory_order_acq_rel) + 1;
    del_index_.mark_deleted(edge_id, del_seq);
    stats_.total_deletes.fetch_add(1, std::memory_order_relaxed);
}

void HelixEngine::merge_vertex_logs(uint32_t vid, bool include_active_log) {
    if (vid >= max_vertices_) return;
    VertexEntry& ent = vdir_->entry(vid);

    utils::SpinLockGuard guard(ent.write_lock, config_.collect_detailed_stats,
                               stats_.lock_contention_spins, stats_.lock_wait_ns);

    storage::MicroLog* head = ent.log_head.load(std::memory_order_relaxed);
    storage::MicroLog* to_merge_head = nullptr;

    if (include_active_log) {
        to_merge_head = head;
    } else if (head != nullptr) {
        to_merge_head = head->next.load(std::memory_order_relaxed);
    }

    bool has_deletes = !del_index_.empty();
    if (to_merge_head == nullptr && !has_deletes) {
        ent.merge_scheduled.store(false, std::memory_order_release);
        return;
    }

    // 1. Collect all edges from the closed (or all) MicroLog segments
    std::vector<storage::TemporalEdge> incoming;
    storage::MicroLog* curr = to_merge_head;
    while (curr != nullptr) {
        size_t sz = curr->get_readable_size();
        const storage::TemporalEdge* ptr = curr->get_edges();
        incoming.insert(incoming.end(), ptr, ptr + sz);
        curr = curr->next.load(std::memory_order_relaxed);
    }

    std::sort(incoming.begin(), incoming.end(), storage::temporal_edge_less);

    // 2. Continuous Commit Protocol:
    //    First atomically publish the new Tier-1 ChunkDirectory (with r_min^active compaction
    //    and epoch-coupled DelIndex reclamation), THEN unlink the merged MicroLog chain.
    if (!incoming.empty() || (has_deletes && ent.pma_dir.load(std::memory_order_relaxed) != nullptr)) {
        uint64_t cur_seq = global_seq_.load(std::memory_order_acquire);
        uint64_t r_min_active = rcu_.min_active_snapshot(cur_seq);
        storage::ChunkedPMA::batch_merge_cow(ent.pma_dir, incoming, del_index_,
                                             r_min_active, config_, rcu_, stats_);
    }

    // 4. Release fence + unlink merged MicroLog chain and retire via RCU
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (to_merge_head != nullptr) {
        if (include_active_log) {
            ent.log_head.store(nullptr, std::memory_order_release);
        } else {
            head->next.store(nullptr, std::memory_order_release);
        }
        ent.closed_segments.store(0, std::memory_order_relaxed);

        rcu_.call_rcu([to_merge_head]() {
            storage::MicroLog* node = to_merge_head;
            while (node != nullptr) {
                storage::MicroLog* nxt = node->next.load(std::memory_order_relaxed);
                delete node;
                node = nxt;
            }
        });
    }

    stats_.bg_merges.fetch_add(1, std::memory_order_relaxed);
    stats_.bg_merged_edges.fetch_add(incoming.size(), std::memory_order_relaxed);
    ent.merge_scheduled.store(false, std::memory_order_release);
}

void HelixEngine::compact_vertex(uint32_t vid, bool include_active_log) {
    merge_vertex_logs(vid, include_active_log);
}

void HelixEngine::flush_all() {
    if (merger_ && merger_->is_running()) {
        merger_->wait_idle();
    }
    for (uint32_t v = 0; v < max_vertices_; ++v) {
        if (vdir_->get_micro_log(v) != nullptr) {
            merge_vertex_logs(v, true);
        }
    }
    rcu_.try_reclaim();
}

std::vector<Edge> HelixEngine::get_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts) const {
    uint64_t r = global_seq_.load(std::memory_order_acquire);
    return get_temporal_edges_at(src, start_ts, end_ts, r);
}

std::vector<Edge> HelixEngine::get_temporal_edges_at(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                                                     uint64_t snapshot_seq) const {
    std::vector<Edge> results;
    if (src >= max_vertices_) return results;

    concurrency::RCUManager::ReadGuard guard(rcu_, snapshot_seq);
    for_each_edge_in_snapshot(src, start_ts, end_ts, snapshot_seq,
                              [&results](const storage::TemporalEdge& e) {
                                  results.push_back(Edge{e.seq, e.target_id, e.timestamp, e.weight});
                              });
    return results;
}

size_t HelixEngine::two_hop_temporal_count(uint32_t start_vid, uint64_t start_ts, uint64_t end_ts) const {
    if (start_vid >= max_vertices_) return 0;
    uint64_t r = global_seq_.load(std::memory_order_acquire);
    concurrency::RCUManager::ReadGuard guard(rcu_, r);

    std::vector<std::pair<uint32_t, uint64_t>> hop1;
    for_each_edge_in_snapshot(start_vid, start_ts, end_ts, r,
                              [&hop1](const storage::TemporalEdge& e) {
                                  hop1.emplace_back(e.target_id, e.timestamp);
                              });

    size_t count = 0;
    for (const auto& [mid, t1] : hop1) {
        for_each_edge_in_snapshot(mid, t1, end_ts, r,
                                  [&count](const storage::TemporalEdge&) { ++count; });
    }
    return count;
}

size_t HelixEngine::bfs(uint32_t start_vid, uint64_t start_ts, uint64_t end_ts) const {
    if (start_vid >= max_vertices_) return 0;
    uint64_t r = global_seq_.load(std::memory_order_acquire);
    concurrency::RCUManager::ReadGuard guard(rcu_, r);

    std::vector<uint8_t> visited(max_vertices_, 0);
    std::queue<uint32_t> q;
    visited[start_vid] = 1;
    q.push(start_vid);
    size_t visited_count = 1;

    while (!q.empty()) {
        uint32_t u = q.front();
        q.pop();
        for_each_edge_in_snapshot(u, start_ts, end_ts, r, [&](const storage::TemporalEdge& e) {
            if (e.target_id < max_vertices_ && !visited[e.target_id]) {
                visited[e.target_id] = 1;
                q.push(e.target_id);
                ++visited_count;
            }
        });
    }
    return visited_count;
}

size_t HelixEngine::sssp(uint32_t start_vid, uint64_t start_ts, uint64_t end_ts,
                         std::vector<double>* dist_out) const {
    if (start_vid >= max_vertices_) return 0;
    uint64_t r = global_seq_.load(std::memory_order_acquire);
    concurrency::RCUManager::ReadGuard guard(rcu_, r);

    constexpr double INF = std::numeric_limits<double>::infinity();
    std::vector<double> dist(max_vertices_, INF);
    using P = std::pair<double, uint32_t>;
    std::priority_queue<P, std::vector<P>, std::greater<P>> pq;

    dist[start_vid] = 0.0;
    pq.emplace(0.0, start_vid);
    size_t settled = 0;

    while (!pq.empty()) {
        const double d = pq.top().first;
        const uint32_t u = pq.top().second;
        pq.pop();
        if (d > dist[u]) continue;
        ++settled;

        for_each_edge_in_snapshot(u, start_ts, end_ts, r, [&](const storage::TemporalEdge& e) {
            if (e.target_id < max_vertices_) {
                double w = (e.weight > 0.0f) ? static_cast<double>(e.weight) : 1.0;
                double nd = d + w;
                if (nd < dist[e.target_id]) {
                    dist[e.target_id] = nd;
                    pq.emplace(nd, e.target_id);
                }
            }
        });
    }

    if (dist_out != nullptr) {
        *dist_out = std::move(dist);
    }
    return settled;
}

} // namespace helix_csr
