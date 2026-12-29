#pragma once

#ifdef HELIX_ENABLE_LIVEGRAPH

#include "../baseline_interface.h"
#include "core/livegraph.hpp"
#include <cstring>
#include <memory>
#include <string_view>

namespace helix_csr {
namespace benchmarks {

// Official LiveGraph (VLDB 2020, thu-pacman/LiveGraph) wrapper.
// Stores 8-byte application timestamp tau + 4-byte weight inside TEL edge_data payload.
class LiveGraphWrapper : public TemporalGraphBaseline {
public:
    struct Payload {
        uint64_t ts;
        float weight;
    };

    std::string name() const override { return "LiveGraph"; }

    void init(size_t max_vertices, size_t /*num_threads*/) override {
        max_vertices_ = max_vertices;
        // 32 GiB virtual reservation (anonymous mmap; physical pages allocated on demand)
        graph_ = std::make_unique<livegraph::Graph>("", "", (1ULL << 35), max_vertices + 16);
        // Pre-allocate vertices [0 .. max_vertices - 1]
        const size_t batch = 4096;
        for (size_t i = 0; i < max_vertices; i += batch) {
            auto txn = graph_->begin_transaction();
            size_t end = std::min(max_vertices, i + batch);
            for (size_t v = i; v < end; ++v) {
                txn.new_vertex();
            }
            txn.commit();
        }
    }

    void insert_edge(uint32_t src, uint32_t dst, uint64_t ts, float weight = 1.0f) override {
        if (src >= max_vertices_ || dst >= max_vertices_) return;
        Payload p{ts, weight};
        std::string_view sv(reinterpret_cast<const char*>(&p), sizeof(Payload));
        for (int attempt = 0; attempt < 64; ++attempt) {
            auto txn = graph_->begin_transaction();
            try {
                txn.put_edge(static_cast<livegraph::vertex_t>(src), 0,
                             static_cast<livegraph::vertex_t>(dst), sv, /*force_insert=*/true);
                txn.commit();
                return;
            } catch (const livegraph::Transaction::RollbackExcept&) {
                txn.abort();
            }
        }
    }

    size_t scan_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                               std::vector<QueryEdge>& out) const override {
        if (src >= max_vertices_) return 0;
        auto txn = graph_->begin_read_only_transaction();
        auto it = txn.get_edges(static_cast<livegraph::vertex_t>(src), 0);
        size_t count = 0;
        while (it.valid()) {
            auto sv = it.edge_data();
            if (sv.size() >= sizeof(Payload)) {
                Payload p;
                std::memcpy(&p, sv.data(), sizeof(Payload));
                if (p.ts >= start_ts && p.ts <= end_ts) {
                    out.push_back(QueryEdge{static_cast<uint32_t>(it.dst_id()), p.ts, p.weight});
                    ++count;
                }
            }
            it.next();
        }
        txn.abort();
        return count;
    }

private:
    size_t max_vertices_ = 0;
    std::unique_ptr<livegraph::Graph> graph_;
};

} // namespace benchmarks
} // namespace helix_csr

#endif // HELIX_ENABLE_LIVEGRAPH
