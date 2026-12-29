#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <algorithm>
#include "core/helix_engine.h"
#include "graph_loader.h"

using namespace helix_csr;
using namespace helix_csr::benchmarks;

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0] << " <dataset_path> <num_threads> <sample_size>\n";
        return 1;
    }

    std::string dataset_path = argv[1];
    int num_threads = std::stoi(argv[2]); // Typically 1 for this test, but preserved for signature
    size_t sample_size = std::stoull(argv[3]);
    (void)num_threads;

    GraphLoader loader(dataset_path);
    uint32_t max_vertex_id = loader.get_max_vertex_id();

    HelixEngine engine(max_vertex_id + 1);
    engine.start_background_workers();
    
    std::cout << "Preloading data...\n";
    loader.reset();
    std::vector<RawEdge> batch_edges;
    size_t fetched = loader.next_batch(100000, batch_edges);
    for (size_t j = 0; j < fetched; ++j) {
        engine.insert_edge(batch_edges[j].source_id, batch_edges[j].target_id, batch_edges[j].timestamp);
    }
    batch_edges.clear();
    
    std::vector<double> latencies;
    latencies.reserve(sample_size);

    std::cout << "Testing visibility latency for " << sample_size << " samples...\n";
    
    for (size_t i = 0; i < sample_size; ++i) {
        uint32_t src = i % (max_vertex_id > 0 ? max_vertex_id : 1);
        uint32_t dst = (i + 1) % (max_vertex_id > 0 ? max_vertex_id : 1);
        uint64_t ts = 10000000000ULL + i;

        auto start = std::chrono::high_resolution_clock::now();
        engine.insert_edge(src, dst, ts);
        
        while (true) {
            auto edges = engine.get_temporal_edges(src, ts, ts);
            bool found = false;
            for (const auto& e : edges) {
                if (e.dst == dst && e.timestamp == ts) {
                    found = true;
                    break;
                }
            }
            if (found) {
                auto end = std::chrono::high_resolution_clock::now();
                latencies.push_back(std::chrono::duration<double, std::micro>(end - start).count());
                break;
            }
        }
    }
    
    engine.stop();

    std::sort(latencies.begin(), latencies.end());

    std::cout << "--- Visibility Benchmark Results ---\n";
    if (!latencies.empty()) {
        std::cout << "P50: " << latencies[latencies.size() * 0.50] << " us\n";
        std::cout << "P90: " << latencies[latencies.size() * 0.90] << " us\n";
        std::cout << "P99: " << latencies[latencies.size() * 0.99] << " us\n";
        std::cout << "P99.9: " << latencies[std::min((size_t)(latencies.size() * 0.999), latencies.size() - 1)] << " us\n";
    }

    return 0;
}