#pragma once

#ifdef HELIX_ENABLE_RADIXGRAPH

#include "../baseline_interface.h"
#include "src/radixgraph.h"
#include <cmath>
#include <memory>

namespace helix_csr {
namespace benchmarks {

// Official RadixGraph (SIGMOD 2026, ForwardStar/RadixGraph) wrapper.
// Space-optimized Radix-tree dynamic graph store. Stores normalized timestamp in edge weight.
class RadixGraphWrapper : public TemporalGraphBaseline {
public:
    std::string name() const override { return "RadixGraph"; }

    void init(size_t max_vertices, size_t num_threads) override {
        max_vertices_ = max_vertices;
        int bits = 1;
        while ((1ULL << bits) < max_vertices + 2) ++bits;
        global_info.is_mixed_workloads = true;
        graph_ = std::make_unique<RadixGraph>(static_cast<int>(max_vertices), bits,
                                              static_cast<int>(num_threads > 0 ? num_threads : 1));
    }

    void set_base_ts(uint64_t base_ts) override { base_ts_ = base_ts; }

    void insert_edge(uint32_t src, uint32_t dst, uint64_t ts, float /*weight*/ = 1.0f) override {
        if (src >= max_vertices_ || dst >= max_vertices_) return;
        // Store relative timestamp offset (ts - base_ts_) in float to avoid 24-bit mantissa truncation
        // on large Unix epoch timestamps (e.g., StackOverflow ~1.4e9).
        float rel = static_cast<float>(ts >= base_ts_ ? (ts - base_ts_) : 0ULL);
        graph_->InsertEdge(static_cast<NodeID>(src), static_cast<NodeID>(dst), rel);
    }

    size_t scan_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                               std::vector<QueryEdge>& out) const override {
        if (src >= max_vertices_) return 0;
        int snap = graph_->GetGlobalTimestamp();
        std::vector<WeightedEdge> nbrs;
        graph_->GetNeighbours(static_cast<NodeID>(src), nbrs, snap);
        size_t count = 0;
        float lo = static_cast<float>(start_ts >= base_ts_ ? (start_ts - base_ts_) : 0ULL);
        float hi = static_cast<float>(end_ts >= base_ts_ ? (end_ts - base_ts_) : 0ULL);
        for (const auto& e : nbrs) {
            if (e.weight >= lo && e.weight <= hi) {
                uint32_t dst_ext = static_cast<uint32_t>(graph_->GetExternalID(const_cast<WeightedEdge&>(e)));
                out.push_back(QueryEdge{dst_ext, base_ts_ + static_cast<uint64_t>(e.weight), 1.0f});
                ++count;
            }
        }
        return count;
    }

private:
    size_t max_vertices_ = 0;
    uint64_t base_ts_ = 0;
    mutable std::unique_ptr<RadixGraph> graph_;
};

} // namespace benchmarks
} // namespace helix_csr

#endif // HELIX_ENABLE_RADIXGRAPH
