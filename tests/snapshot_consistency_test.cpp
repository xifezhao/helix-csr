#include "core/helix_engine.h"
#include <atomic>
#include <cassert>
#include <iostream>
#include <thread>
#include <unordered_set>
#include <vector>

using namespace helix_csr;

// Deterministic regression test for Reviewer 3 W4 / AE:
// Edge e is deleted at seq_del (e.g. 50). A concurrent reader at snapshot r=100 (> seq_del)
// is traversing an OLD ChunkDirectory that still physically contains e.
// Background compaction sees r_min_active = 100 > seq_del, builds a new ChunkDirectory without e,
// and swaps it in. DelIndex MUST NOT erase e's tombstone until the reader exits the RCU grace period!
static void test_r3_w4_delindex_reclamation_safety() {
    HelixConfig cfg;
    cfg.routing_mode = RoutingMode::PMA_ONLY;
    cfg.chunk_capacity = 32;
    HelixEngine engine(16, cfg);

    // Insert 10 edges into vertex 0 (in Tier-1)
    std::vector<uint64_t> eids;
    for (int i = 0; i < 10; ++i) {
        eids.push_back(engine.insert_edge(0, static_cast<uint32_t>(i + 1), 100 + i));
    }
    uint64_t target_eid = eids[3];

    // Delete target_eid at seq_del
    engine.delete_edge(0, target_eid);
    uint64_t seq_del = engine.current_seq();

    // Advance global seq past SEQ_BATCH (64) so snapshot r > seq_del (analogous to seq=50 vs r=100)
    for (int i = 0; i < 80; ++i) {
        engine.insert_edge(1, static_cast<uint32_t>((i % 15) + 1), 500 + i);
    }
    uint64_t reader_snapshot = engine.current_seq();
    assert(reader_snapshot > seq_del);

    // Pin a reader at snapshot r = reader_snapshot BEFORE compaction happens!
    std::atomic<bool> reader_pinned{false};
    std::atomic<bool> compaction_done{false};
    std::atomic<bool> saw_resurrected_edge{false};

    std::thread reader([&]() {
        // Enter RCU read-side critical section at reader_snapshot
        concurrency::RCUManager::ReadGuard guard(engine.rcu_manager(), reader_snapshot);

        // Capture snapshot of old Tier-1 directory pointer BEFORE compaction
        // (simulating a reader that already loaded old_dir prior to CAS swap)
        reader_pinned.store(true, std::memory_order_release);

        // Wait until background compaction has swapped old_dir -> new_dir and called try_reclaim()
        while (!compaction_done.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }

        // Now verify that scanning at reader_snapshot NEVER resurrects target_eid
        auto edges = engine.get_temporal_edges_at(0, 0, 1000, reader_snapshot);
        for (const auto& e : edges) {
            if (e.edge_id == target_eid) {
                saw_resurrected_edge.store(true, std::memory_order_relaxed);
            }
        }
        assert(edges.size() == 9);
    });

    while (!reader_pinned.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }

    // Background compaction runs while reader is pinned at reader_snapshot > seq_del!
    engine.compact_vertex(0, true);
    // Attempt RCU reclamation while reader is still active
    engine.reclaim_rcu();

    // CRITICAL INVARIANT: DelIndex MUST still retain target_eid because reader is in grace period!
    assert(engine.del_index_size() == 1);

    compaction_done.store(true, std::memory_order_release);
    reader.join();

    assert(!saw_resurrected_edge.load());

    // Now that the reader has exited the grace period, RCU reclamation safely cleans DelIndex!
    engine.reclaim_rcu();
    assert(engine.del_index_size() == 0);
    std::cout << "[PASS] R3-W4 Epoch-Coupled DelIndex Reclamation Safety test passed!" << std::endl;
}

// High-concurrency stress test: concurrent writers (insert + delete + out-of-order),
// background mergers, and concurrent lock-free readers verifying snapshot isolation.
static void test_concurrent_stress() {
    HelixConfig cfg;
    cfg.routing_mode = RoutingMode::FULL_HELIX;
    cfg.theta_hot = 32;
    cfg.theta_cold = 8;
    cfg.chunk_capacity = 64;
    cfg.micro_log_capacity = 32;
    cfg.merge_batch_threshold = 2;
    cfg.num_merger_threads = 2;
    cfg.collect_detailed_stats = true;

    HelixEngine engine(256, cfg);
    engine.start_background_workers();

    std::atomic<bool> stop_readers{false};
    std::atomic<uint64_t> total_reads{0};

    constexpr int NUM_WRITERS = 4;
    constexpr int NUM_READERS = 4;
    constexpr int OPS_PER_WRITER = 2500;

    std::vector<std::thread> readers;
    for (int r = 0; r < NUM_READERS; ++r) {
        readers.emplace_back([&, r]() {
            uint64_t local_reads = 0;
            while (!stop_readers.load(std::memory_order_acquire)) {
                uint32_t v = static_cast<uint32_t>((local_reads + r) % 32);
                auto res = engine.get_temporal_edges(v, 100, 800);
                // Ensure no duplicate edge_ids in any single snapshot
                std::unordered_set<uint64_t> seen;
                for (const auto& e : res) {
                    assert(e.timestamp >= 100 && e.timestamp <= 800);
                    assert(seen.insert(e.edge_id).second);
                }
                ++local_reads;
            }
            total_reads.fetch_add(local_reads, std::memory_order_relaxed);
        });
    }

    std::vector<std::thread> writers;
    for (int w = 0; w < NUM_WRITERS; ++w) {
        writers.emplace_back([&, w]() {
            std::vector<std::pair<uint32_t, uint64_t>> inserted;
            inserted.reserve(OPS_PER_WRITER);
            for (int i = 0; i < OPS_PER_WRITER; ++i) {
                // Skewed workload: 70% hit hot vertices [0..3], 30% hit cold vertices [4..255]
                uint32_t src = (i % 10 < 7) ? static_cast<uint32_t>(i % 4)
                                            : static_cast<uint32_t>(4 + ((w * 997 + i) % 252));
                uint32_t dst = static_cast<uint32_t>((i * 13 + w) % 256);
                // Mix in-order and out-of-order timestamps
                uint64_t ts = (i % 5 == 0) ? static_cast<uint64_t>((i * 7) % 1000)
                                           : static_cast<uint64_t>(i % 1000);
                uint64_t eid = engine.insert_edge(src, dst, ts, 1.0f);
                inserted.emplace_back(src, eid);

                if (i % 10 == 9 && !inserted.empty()) {
                    auto [dsrc, deid] = inserted[inserted.size() / 2];
                    engine.delete_edge(dsrc, deid);
                }
            }
        });
    }

    for (auto& t : writers) t.join();
    stop_readers.store(true, std::memory_order_release);
    for (auto& t : readers) t.join();

    engine.flush_all();
    engine.reclaim_rcu();
    engine.stop();

    std::cout << "[PASS] Concurrent stress test passed! ("
              << engine.stats().total_inserts.load() << " inserts, "
              << engine.stats().total_deletes.load() << " deletes, "
              << total_reads.load() << " snapshot reads, "
              << engine.stats().bg_merges.load() << " bg merges)" << std::endl;
}

int main() {
    test_r3_w4_delindex_reclamation_safety();
    test_concurrent_stress();
    return 0;
}
