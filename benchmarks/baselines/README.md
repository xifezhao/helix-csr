# Baseline Integrations

This directory is intended to hold wrapper implementations for baseline graph storage systems evaluated in the HELIX-CSR paper.

## Baseline Systems Evaluated

The paper compares HELIX-CSR against the following state-of-the-art dynamic graph storage systems:

1. **GraphOne**: A hybrid graph store handling both analytics and transactions.
   - Repository: [https://github.com/the-data-lab/GraphOne](https://github.com/the-data-lab/GraphOne)
2. **LiveGraph**: A transaction-enabled graph database with MVCC.
   - Repository: [https://github.com/truerealitygo/LiveGraph](https://github.com/truerealitygo/LiveGraph)
3. **Teseo**: A concurrent B-tree-based graph storage system.
   - Repository: [https://github.com/cwida/teseo](https://github.com/cwida/teseo)

*Note: The official repositories for these systems must be cloned and compiled separately according to their respective instructions.*

## Wrapper Interface

To integrate a baseline system with the HELIX-CSR benchmark suite, you must implement a wrapper class that exposes the same basic interface used by the benchmark drivers.

### Code Skeleton

```cpp
#pragma once

#include <cstdint>
#include <vector>

namespace helix_csr {
namespace benchmarks {

struct BaselineEdge {
    uint32_t dst;
    uint64_t timestamp;
};

class BaselineWrapper {
public:
    // Initialize the baseline system
    BaselineWrapper(size_t max_vertices) {
        // Initialization code...
    }

    ~BaselineWrapper() {
        // Cleanup code...
    }

    // Insert an edge into the baseline system
    void insert_edge(uint32_t src, uint32_t dst, uint64_t timestamp) {
        // Insertion code...
    }

    // Retrieve temporal edges for a given vertex within a time window
    std::vector<BaselineEdge> get_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts) {
        std::vector<BaselineEdge> result;
        // Query code...
        return result;
    }
    
    // (Optional) Background maintenance tasks if needed by the baseline
    void start_background_workers() {
        // Background thread initialization...
    }
    
    void stop() {
        // Shutdown logic...
    }
};

} // namespace benchmarks
} // namespace helix_csr
```
