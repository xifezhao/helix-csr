#include <iostream>
#include <vector>
#include <string>
#include <sys/resource.h>
#include "core/helix_engine.h"
#include "graph_loader.h"
#include "utils/memory_pool.h"

using namespace helix_csr;
using namespace helix_csr::benchmarks;
using namespace helix_csr::utils;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <dataset_path>\n";
        return 1;
    }

    std::string dataset_path = argv[1];

    GraphLoader loader(dataset_path);
    uint32_t max_vertex_id = loader.get_max_vertex_id();

    loader.reset();
    size_t total_edges = 0;
    std::vector<RawEdge> temp;
    while (true) {
        size_t count = loader.next_batch(1000000, temp);
        if (count == 0) break;
        total_edges += count;
    }
    
    HelixEngine engine(max_vertex_id + 1);
    engine.start_background_workers();

    loader.reset();
    size_t batch_size = total_edges / 10;
    if (batch_size == 0) batch_size = 1;

    auto& mem_pool = MemoryPool::get_instance();
    
    std::cout << "Progress%,RSS_GB,Redundancy_Ratio\n";

    size_t ingested = 0;
    std::vector<RawEdge> batch_edges;
    for (int i = 1; i <= 10; ++i) {
        size_t to_fetch = (i == 10) ? (total_edges - ingested) : batch_size;
        size_t fetched = loader.next_batch(to_fetch, batch_edges);
        for (size_t j = 0; j < fetched; ++j) {
            engine.insert_edge(batch_edges[j].source_id, batch_edges[j].target_id, batch_edges[j].timestamp);
        }
        ingested += fetched;
        batch_edges.clear();
        
        struct rusage r_usage;
        getrusage(RUSAGE_SELF, &r_usage);
#ifdef __APPLE__
        // macOS returns bytes
        double rss_gb = r_usage.ru_maxrss / (1024.0 * 1024.0 * 1024.0);
#else
        // Linux returns kilobytes
        double rss_gb = r_usage.ru_maxrss / (1024.0 * 1024.0);
#endif

        std::cout << (i * 10) << "%," << rss_gb << "," << mem_pool.get_redundancy_ratio() << "\n";
    }

    engine.stop();
    return 0;
}
