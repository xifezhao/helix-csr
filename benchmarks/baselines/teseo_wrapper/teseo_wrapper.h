#pragma once

#ifdef HELIX_ENABLE_TESEO

#include "../baseline_interface.h"
#include "teseo.hpp"
#include <memory>

namespace helix_csr {
namespace benchmarks {

// Official Teseo (VLDB 2021, cwida/teseo) wrapper.
// Uses vertex IDs shifted by +1 (Teseo requires vertex_id > 0) and stores timestamp in double weight.
class TeseoWrapper : public TemporalGraphBaseline {
public:
    std::string name() const override { return "Teseo"; }

    void init(size_t max_vertices, size_t /*num_threads*/) override {
        max_vertices_ = max_vertices;
        db_ = std::make_unique<teseo::Teseo>();
        db_->register_thread();
        const size_t batch = 4096;
        for (size_t i = 0; i < max_vertices; i += batch) {
            auto tx = db_->start_transaction();
            size_t end = std::min(max_vertices, i + batch);
            for (size_t v = i; v < end; ++v) {
                tx.insert_vertex(static_cast<uint64_t>(v) + 1ULL);
            }
            tx.commit();
        }
        db_->unregister_thread();
    }

    void register_worker(size_t /*tid*/) override {
        db_->register_thread();
    }

    void unregister_worker(size_t /*tid*/) override {
        db_->unregister_thread();
    }

    void insert_edge(uint32_t src, uint32_t dst, uint64_t ts, float /*weight*/ = 1.0f) override {
        if (src >= max_vertices_ || dst >= max_vertices_ || src == dst) return;
        try {
            auto tx = db_->start_transaction();
            tx.insert_edge(static_cast<uint64_t>(src) + 1ULL,
                           static_cast<uint64_t>(dst) + 1ULL,
                           static_cast<double>(ts));
            tx.commit();
        } catch (const teseo::EdgeError&) {
            // Teseo enforces simple-graph uniqueness per (src, dst); ignore duplicate edge pairs
        } catch (const teseo::TransactionConflict&) {
            // Retry once on optimistic conflict
            try {
                auto tx = db_->start_transaction();
                tx.insert_edge(static_cast<uint64_t>(src) + 1ULL,
                               static_cast<uint64_t>(dst) + 1ULL,
                               static_cast<double>(ts));
                tx.commit();
            } catch (...) {}
        }
    }

    size_t scan_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                               std::vector<QueryEdge>& out) const override {
        if (src >= max_vertices_) return 0;
        size_t count = 0;
        auto tx = db_->start_transaction(/*read_only=*/true);
        auto it = tx.iterator();
        it.edges(static_cast<uint64_t>(src) + 1ULL, /*logical=*/false,
                 [&](uint64_t dst_shifted, double weight) {
                     uint64_t ts = static_cast<uint64_t>(weight);
                     if (ts >= start_ts && ts <= end_ts) {
                         out.push_back(QueryEdge{static_cast<uint32_t>(dst_shifted - 1ULL), ts, 1.0f});
                         ++count;
                     }
                 });
        return count;
    }

private:
    size_t max_vertices_ = 0;
    mutable std::unique_ptr<teseo::Teseo> db_;
};

} // namespace benchmarks
} // namespace helix_csr

#endif // HELIX_ENABLE_TESEO
