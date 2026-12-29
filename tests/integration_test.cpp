#include "core/helix_engine.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <vector>
#include <atomic>

using namespace helix_csr;

void test_basic_workflow() {
    std::cout << "Testing basic workflow..." << std::endl;
    HelixEngine engine(1000);
    
    for (uint32_t i = 0; i < 100; ++i) {
        engine.insert_edge(1, i, 1000 + i);
    }
    
    auto edges = engine.get_temporal_edges(1, 1000, 1100);
    assert(edges.size() == 100 && "Basic workflow failed: incorrect edge count");
    
    for (size_t i = 0; i < edges.size(); ++i) {
        assert(edges[i].dst == i && "Basic workflow failed: incorrect dst");
        assert(edges[i].timestamp == 1000 + i && "Basic workflow failed: incorrect timestamp");
    }
    std::cout << "Basic workflow test passed." << std::endl;
}

void test_hysteresis_router() {
    std::cout << "Testing hysteresis router (hot vertex classification)..." << std::endl;
    HelixEngine engine(1000);
    
    // Insert many edges to the same vertex to trigger hot classification
    for (uint32_t i = 0; i < 5000; ++i) {
        engine.insert_edge(2, i, 2000 + i);
    }
    
    auto edges = engine.get_temporal_edges(2, 2000, 7000);
    assert(edges.size() == 5000 && "Hysteresis router test failed: incorrect edge count");
    std::cout << "Hysteresis router test passed." << std::endl;
}

void test_chunked_pma() {
    std::cout << "Testing ChunkedPMA (sorted order)..." << std::endl;
    HelixEngine engine(1000);
    
    // Insert edges out of order
    engine.insert_edge(3, 10, 3005);
    engine.insert_edge(3, 20, 3001);
    engine.insert_edge(3, 30, 3010);
    engine.insert_edge(3, 40, 3008);
    
    auto edges = engine.get_temporal_edges(3, 3000, 3100);
    assert(edges.size() == 4 && "ChunkedPMA test failed: incorrect edge count");
    
    // Verify sorted by timestamp
    for (size_t i = 1; i < edges.size(); ++i) {
        assert(edges[i-1].timestamp <= edges[i].timestamp && "ChunkedPMA test failed: not sorted by timestamp");
    }
    std::cout << "ChunkedPMA test passed." << std::endl;
}

void test_multi_threaded() {
    std::cout << "Testing multi-threaded correctness..." << std::endl;
    HelixEngine engine(1000);
    engine.start_background_workers();
    
    const int num_threads = 4;
    const int edges_per_thread = 1000;
    std::vector<std::thread> threads;
    
    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&engine, t, edges_per_thread]() {
            for (int i = 0; i < edges_per_thread; ++i) {
                engine.insert_edge(4, t * edges_per_thread + i, 4000 + t * edges_per_thread + i);
            }
        });
    }
    
    for (auto& th : threads) {
        th.join();
    }
    
    engine.stop();
    
    auto edges = engine.get_temporal_edges(4, 4000, 4000 + num_threads * edges_per_thread);
    assert(edges.size() == num_threads * edges_per_thread && "Multi-threaded test failed: missing edges");
    std::cout << "Multi-threaded correctness test passed." << std::endl;
}

int main() {
    test_basic_workflow();
    test_hysteresis_router();
    test_chunked_pma();
    test_multi_threaded();
    
    std::cout << "All integration tests passed successfully!" << std::endl;
    return 0;
}
