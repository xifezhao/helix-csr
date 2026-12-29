#include <iostream>
#include <vector>
#include <string>
#include <thread>
#include <chrono>
#include <mutex>
#include <atomic>
#include "core/helix_engine.h"
#include "graph_loader.h"
#include "utils/metrics_profiler.h"
#include "utils/memory_pool.h"

using namespace helix_csr;
using namespace helix_csr::benchmarks;
using namespace helix_csr::utils;

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0] << " <dataset_path> <num_threads> <batch_size>\n";
        return 1;
    }
    
    std::string dataset_path = argv[1];
    int num_threads = std::stoi(argv[2]);
    size_t batch_size = std::stoull(argv[3]);

    GraphLoader loader(dataset_path);
    uint32_t max_vertex_id = loader.get_max_vertex_id();

    HelixEngine engine(max_vertex_id + 1);
    engine.start_background_workers();
    
    loader.reset();

    std::vector<std::thread> threads;
    std::mutex loader_mutex;
    std::atomic<size_t> total_edges{0};

    auto start_time = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&]() {
            std::vector<RawEdge> batch_edges;
            while (true) {
                size_t fetched = 0;
                {
                    std::lock_guard<std::mutex> lock(loader_mutex);
                    fetched = loader.next_batch(batch_size, batch_edges);
                }
                
                if (fetched == 0) break;

                for (size_t j = 0; j < fetched; ++j) {
                    engine.insert_edge(batch_edges[j].source_id, batch_edges[j].target_id, batch_edges[j].timestamp);
                }
                total_edges += fetched;
                batch_edges.clear();
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    auto end_time = std::chrono::high_resolution_clock::now();
    double duration_s = std::chrono::duration<double>(end_time - start_time).count();
    
    engine.stop();

    auto& profiler = MetricsProfiler::get_instance();
    auto& mem_pool = MemoryPool::get_instance();

    std::cout << "--- Ingestion Benchmark Results ---\n";
    std::cout << "Total Edges Processed: " << total_edges.load() << "\n";
    std::cout << "Total Edges Ingested (Profiler): " << profiler.get_total_ingested_edges() << "\n";
    std::cout << "Hot Routed Edges: " << profiler.get_hot_routed_edges() << "\n";
    std::cout << "Cold Routed Edges: " << profiler.get_cold_routed_edges() << "\n";
    std::cout << "Time Elapsed: " << duration_s << " s\n";
    std::cout << "Real Throughput: " << total_edges.load() / duration_s << " edges/s\n";
    std::cout << "Redundancy Ratio: " << mem_pool.get_redundancy_ratio() << "\n";

    return 0;
}
