#include "core/helix_engine.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <random>
#include <vector>

using namespace helix_csr;

static void test_basic_and_out_of_order(RoutingMode mode, bool enable_bit) {
    HelixConfig cfg;
    cfg.routing_mode = mode;
    cfg.theta_hot = 16;
    cfg.theta_cold = 4;
    cfg.chunk_capacity = 32;
    cfg.micro_log_capacity = 16;
    cfg.merge_batch_threshold = 2;
    cfg.enable_bit_index = enable_bit;
    cfg.collect_detailed_stats = true;

    HelixEngine engine(100, cfg);
    engine.start_background_workers();

    // Insert 500 edges to vertex 0 with intentionally out-of-order timestamps
    std::mt19937 rng(42);
    std::vector<uint64_t> timestamps;
    for (int i = 0; i < 500; ++i) {
        timestamps.push_back(static_cast<uint64_t>(i * 10));
    }
    std::shuffle(timestamps.begin(), timestamps.end(), rng);

    for (size_t i = 0; i < timestamps.size(); ++i) {
        engine.insert_edge(0, static_cast<uint32_t>((i % 50) + 1), timestamps[i], 1.5f);
    }

    // Query full range before flush
    auto all_before = engine.get_temporal_edges(0, 0, 10000);
    assert(all_before.size() == 500);

    // Query narrow temporal window [1000, 1990] -> exactly 100 edges
    auto win_before = engine.get_temporal_edges(0, 1000, 1990);
    assert(win_before.size() == 100);

    // Flush all logs into Tier-1 ChunkedPMA and verify fence pruning works
    engine.flush_all();
    auto all_after = engine.get_temporal_edges(0, 0, 10000);
    assert(all_after.size() == 500);

    auto win_after = engine.get_temporal_edges(0, 1000, 1990);
    assert(win_after.size() == 100);
    for (const auto& e : win_after) {
        assert(e.timestamp >= 1000 && e.timestamp <= 1990);
    }

    // Verify BFS & SSSP on a small chain 10 -> 11 -> 12 -> 13
    engine.insert_edge(10, 11, 100, 2.0f);
    engine.insert_edge(11, 12, 200, 3.0f);
    engine.insert_edge(12, 13, 300, 4.0f);
    assert(engine.bfs(10, 0, 500) == 4);
    assert(engine.bfs(10, 0, 150) == 2);

    std::vector<double> dist;
    size_t settled = engine.sssp(10, 0, 500, &dist);
    assert(settled == 4);
    assert(dist[13] == 9.0);

    engine.stop();
}

int main() {
    test_basic_and_out_of_order(RoutingMode::FULL_HELIX, false);
    test_basic_and_out_of_order(RoutingMode::FULL_HELIX, true);
    test_basic_and_out_of_order(RoutingMode::PMA_ONLY, false);
    test_basic_and_out_of_order(RoutingMode::FIXED_LOG_PMA, false);
    test_basic_and_out_of_order(RoutingMode::NO_HYSTERESIS, false);
    std::cout << "[PASS] All smoke tests across 4 routing modes + BIT passed!" << std::endl;
    return 0;
}
