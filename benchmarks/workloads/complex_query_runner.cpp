#include <iostream>
#include <vector>
#include <string>
#include <random>
#include <algorithm>
#include <chrono>
#include <thread>
#include <atomic>
#include "core/helix_engine.h"
#include "graph_loader.h"

using namespace helix_csr;
using namespace helix_csr::benchmarks;

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0] << " <dataset_path> <num_threads> <total_queries> [window_seconds]\n";
        return 1;
    }

    std::string dataset_path = argv[1];
    int num_threads = std::stoi(argv[2]);
    size_t total_queries = std::stoull(argv[3]);
    uint64_t window_seconds = (argc > 4) ? std::stoull(argv[4]) : 3600;

    GraphLoader loader(dataset_path);
    uint32_t max_vertex_id = loader.get_max_vertex_id();

    HelixEngine engine(max_vertex_id + 1);
    
    std::cout << "Loading data...\n";
    loader.reset();
    std::vector<RawEdge> batch_edges;
    size_t batch_size = 1000000;
    uint64_t max_ts = 0;
    while (true) {
        size_t fetched = loader.next_batch(batch_size, batch_edges);
        if (fetched == 0) break;
        for (size_t j = 0; j < fetched; ++j) {
            engine.insert_edge(batch_edges[j].source_id, batch_edges[j].target_id, batch_edges[j].timestamp);
            if (batch_edges[j].timestamp > max_ts) {
                max_ts = batch_edges[j].timestamp;
            }
        }
        batch_edges.clear();
    }
    std::cout << "Data loaded.\n";

    std::vector<std::thread> threads;
    std::vector<double> latencies(total_queries, 0.0);
    std::atomic<size_t> query_idx{0};

    auto start_time = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&, i]() {
            std::mt19937 gen(2024 + i);
            std::uniform_int_distribution<uint32_t> vid_dist(0, max_vertex_id);
            
            while (true) {
                size_t q = query_idx.fetch_add(1);
                if (q >= total_queries) break;

                uint32_t vid = vid_dist(gen);
                uint64_t end_ts = max_ts;
                uint64_t start_ts = (end_ts > window_seconds) ? (end_ts - window_seconds) : 0;

                auto q_start = std::chrono::high_resolution_clock::now();
                
                // 1-hop
                auto hop1 = engine.get_temporal_edges(vid, start_ts, end_ts);
                size_t hop2_count = 0;
                
                // 2-hop
                for (const auto& e : hop1) {
                    auto hop2 = engine.get_temporal_edges(e.dst, start_ts, end_ts);
                    hop2_count += hop2.size();
                }
                
                auto q_end = std::chrono::high_resolution_clock::now();

                volatile size_t count = hop2_count;
                (void)count;

                latencies[q] = std::chrono::duration<double, std::micro>(q_end - q_start).count();
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    auto end_time = std::chrono::high_resolution_clock::now();
    double duration_s = std::chrono::duration<double>(end_time - start_time).count();

    std::sort(latencies.begin(), latencies.end());
    double avg_latency = 0.0;
    for (double l : latencies) avg_latency += l;
    avg_latency /= total_queries;

    double p99_latency = latencies[std::min((size_t)(total_queries * 0.99), total_queries - 1)];

    std::cout << "--- Complex Query (2-Hop) Benchmark Results ---\n";
    std::cout << "Window (s): " << window_seconds << "\n";
    std::cout << "Total Queries: " << total_queries << "\n";
    std::cout << "Elapsed Time: " << duration_s << " s\n";
    std::cout << "Average Latency: " << avg_latency << " us\n";
    std::cout << "P99 Latency: " << p99_latency << " us\n";

    return 0;
}
