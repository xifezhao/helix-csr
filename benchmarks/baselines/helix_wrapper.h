#pragma once

#include "baseline_interface.h"
#include "core/helix_engine.h"
#include <memory>
#include <string>

namespace helix_csr {
namespace benchmarks {

class HelixWrapper : public TemporalGraphBaseline {
public:
    explicit HelixWrapper(std::string label, HelixConfig cfg = HelixConfig{})
        : label_(std::move(label)), cfg_(cfg) {}

    std::string name() const override { return label_; }

    void init(size_t max_vertices, size_t /*num_threads*/) override {
        engine_ = std::make_unique<HelixEngine>(max_vertices, cfg_);
        engine_->start_background_workers();
    }

    void insert_edge(uint32_t src, uint32_t dst, uint64_t ts, float weight = 1.0f) override {
        engine_->insert_edge(src, dst, ts, weight);
    }

    void flush() override {
        if (engine_) engine_->wait_background_idle();
    }

    size_t scan_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                               std::vector<QueryEdge>& out) const override {
        auto res = engine_->get_temporal_edges(src, start_ts, end_ts);
        out.reserve(out.size() + res.size());
        for (const auto& e : res) {
            out.push_back(QueryEdge{e.dst, e.timestamp, e.weight});
        }
        return res.size();
    }

    size_t two_hop_temporal_count(uint32_t src, uint64_t start_ts, uint64_t end_ts) const override {
        return engine_->two_hop_temporal_count(src, start_ts, end_ts);
    }

    size_t bfs(uint32_t start_vid, size_t /*max_vertices*/,
               uint64_t start_ts, uint64_t end_ts) const override {
        return engine_->bfs(start_vid, start_ts, end_ts);
    }

    size_t sssp(uint32_t start_vid, size_t /*max_vertices*/,
                uint64_t start_ts, uint64_t end_ts) const override {
        return engine_->sssp(start_vid, start_ts, end_ts);
    }

    HelixEngine* raw_engine() { return engine_.get(); }
    const HelixEngine* raw_engine() const { return engine_.get(); }

private:
    std::string label_;
    HelixConfig cfg_;
    std::unique_ptr<HelixEngine> engine_;
};

} // namespace benchmarks
} // namespace helix_csr
