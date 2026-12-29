#pragma once

#ifdef HELIX_ENABLE_GTX

#include "../baseline_interface.h"
#include "core/bwgraph.hpp"
#include "core/gtx_transaction.hpp"
#include <cstring>
#include <memory>
#include <string_view>
#include <thread>

namespace helix_csr {
namespace benchmarks {

// Official GTX (SIGMOD 2025, Jiboxiake/GTX-SIGMOD2025) wrapper.
// Latch-free write-optimized transactional graph store (Bw-Graph architecture).
class GTXWrapper : public TemporalGraphBaseline {
public:
    struct Payload {
        uint64_t ts;
        float weight;
    };

    ~GTXWrapper() override {
        if (graph_) {
            graph_->get_commit_manager().shutdown_signal();
            if (commit_worker_.joinable()) {
                commit_worker_.join();
            }
        }
    }

    std::string name() const override { return "GTX"; }

    void init(size_t max_vertices, size_t /*num_threads*/) override {
        max_vertices_ = max_vertices;
        graph_ = std::make_unique<GTX::BwGraph>("", (1ULL << 35), "");
        commit_worker_ = std::thread([this]() {
            graph_->get_commit_manager().server_loop();
        });

        // Pre-allocate vertex index entries [1 .. max_vertices] (GTX vid starts at 1)
        auto& vindex = graph_->get_vertex_index();
        auto& bmgr = graph_->get_block_manager();
        for (size_t i = 0; i < max_vertices; ++i) {
            GTX::vertex_t vid = vindex.get_next_vid();
            auto& ventry = graph_->get_vertex_index_entry(vid);
            ventry.vertex_delta_chain_head_ptr =
                bmgr.alloc(GTX::size_to_order(sizeof(GTX::VertexDeltaHeader)) + 1);
            auto* vdelta = bmgr.convert<GTX::VertexDeltaHeader>(
                ventry.vertex_delta_chain_head_ptr.load());
            vdelta->fill_metadata(0, 8, 6);
            ventry.edge_label_block_ptr =
                bmgr.alloc(GTX::size_to_order(sizeof(GTX::EdgeLabelBlock)));
            auto* lblock = bmgr.convert<GTX::EdgeLabelBlock>(ventry.edge_label_block_ptr);
            lblock->fill_information(vid, &bmgr);
            lblock->writer_lookup_label(1, &graph_->get_txn_tables(), 0);
            ventry.valid.store(true);
        }
    }

    void insert_edge(uint32_t src, uint32_t dst, uint64_t ts, float weight = 1.0f) override {
        if (src >= max_vertices_ || dst >= max_vertices_) return;
        Payload p{ts, weight};
        std::string_view sv(reinterpret_cast<const char*>(&p), sizeof(Payload));
        auto txn = graph_->begin_read_write_transaction();
        txn.checked_single_put_edge(static_cast<GTX::vertex_t>(src) + 1ULL,
                                    static_cast<GTX::vertex_t>(dst) + 1ULL,
                                    1, sv);
        txn.commit();
    }

    size_t scan_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                               std::vector<QueryEdge>& out) const override {
        if (src >= max_vertices_) return 0;
        auto txn = graph_->begin_read_only_transaction();
        auto res = txn.simple_get_edges(static_cast<GTX::vertex_t>(src) + 1ULL, 1);
        auto& it = res.second;
        size_t count = 0;
        while (GTX::BaseEdgeDelta* delta = it.next_delta()) {
            if (delta->data_length >= sizeof(Payload)) {
                const char* raw = it.get_data(delta->data_offset);
                Payload p;
                std::memcpy(&p, raw, sizeof(Payload));
                if (p.ts >= start_ts && p.ts <= end_ts) {
                    out.push_back(QueryEdge{static_cast<uint32_t>(delta->toID - 1ULL), p.ts, p.weight});
                    ++count;
                }
            }
        }
        txn.commit();
        return count;
    }

private:
    size_t max_vertices_ = 0;
    std::unique_ptr<GTX::BwGraph> graph_;
    std::thread commit_worker_;
};

} // namespace benchmarks
} // namespace helix_csr

#endif // HELIX_ENABLE_GTX
