#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace helix_csr {
namespace benchmarks {

// Binary-serializable raw edge record (24 bytes)
struct RawEdge {
    uint32_t src;
    uint32_t dst;
    uint64_t ts;
    float weight;
    uint32_t pad;
};
static_assert(sizeof(RawEdge) == 24, "RawEdge must be 24 bytes");

struct QueryEdge {
    uint32_t dst;
    uint64_t ts;
    float weight;
};

class TemporalGraphBaseline {
public:
    virtual ~TemporalGraphBaseline() = default;

    virtual std::string name() const = 0;
    virtual void init(size_t max_vertices, size_t num_threads) = 0;
    virtual void set_base_ts(uint64_t /*base_ts*/) {}

    // Optional thread registration hooks for systems like Teseo
    virtual void register_worker(size_t /*tid*/) {}
    virtual void unregister_worker(size_t /*tid*/) {}

    virtual void insert_edge(uint32_t src, uint32_t dst, uint64_t ts, float weight = 1.0f) = 0;
    virtual void flush() {}

    // Temporal range query [start_ts, end_ts]
    virtual size_t scan_temporal_edges(uint32_t src, uint64_t start_ts, uint64_t end_ts,
                                       std::vector<QueryEdge>& out) const = 0;

    // 2-hop temporal path count: src -(t1)-> mid -(t2)-> dst with start_ts <= t1 <= t2 <= end_ts
    virtual size_t two_hop_temporal_count(uint32_t src, uint64_t start_ts, uint64_t end_ts) const {
        std::vector<QueryEdge> hop1;
        scan_temporal_edges(src, start_ts, end_ts, hop1);
        std::vector<QueryEdge> hop2;
        size_t total = 0;
        for (const auto& e : hop1) {
            hop2.clear();
            total += scan_temporal_edges(e.dst, e.ts, end_ts, hop2);
        }
        return total;
    }

    // BFS within temporal window [start_ts, end_ts]
    virtual size_t bfs(uint32_t start_vid, size_t max_vertices,
                       uint64_t start_ts, uint64_t end_ts) const {
        if (start_vid >= max_vertices) return 0;
        std::vector<uint8_t> visited(max_vertices, 0);
        std::queue<uint32_t> q;
        std::vector<QueryEdge> nbrs;
        visited[start_vid] = 1;
        q.push(start_vid);
        size_t count = 1;
        while (!q.empty()) {
            uint32_t u = q.front();
            q.pop();
            nbrs.clear();
            scan_temporal_edges(u, start_ts, end_ts, nbrs);
            for (const auto& e : nbrs) {
                if (e.dst < max_vertices && !visited[e.dst]) {
                    visited[e.dst] = 1;
                    q.push(e.dst);
                    ++count;
                }
            }
        }
        return count;
    }

    // SSSP (Dijkstra) within temporal window [start_ts, end_ts]
    virtual size_t sssp(uint32_t start_vid, size_t max_vertices,
                        uint64_t start_ts, uint64_t end_ts) const {
        if (start_vid >= max_vertices) return 0;
        constexpr double INF = std::numeric_limits<double>::infinity();
        std::vector<double> dist(max_vertices, INF);
        using P = std::pair<double, uint32_t>;
        std::priority_queue<P, std::vector<P>, std::greater<P>> pq;
        std::vector<QueryEdge> nbrs;
        dist[start_vid] = 0.0;
        pq.emplace(0.0, start_vid);
        size_t settled = 0;
        while (!pq.empty()) {
            double d = pq.top().first;
            uint32_t u = pq.top().second;
            pq.pop();
            if (d > dist[u]) continue;
            ++settled;
            nbrs.clear();
            scan_temporal_edges(u, start_ts, end_ts, nbrs);
            for (const auto& e : nbrs) {
                if (e.dst < max_vertices) {
                    double w = (e.weight > 0.0f) ? static_cast<double>(e.weight) : 1.0;
                    double nd = d + w;
                    if (nd < dist[e.dst]) {
                        dist[e.dst] = nd;
                        pq.emplace(nd, e.dst);
                    }
                }
            }
        }
        return settled;
    }
};

} // namespace benchmarks
} // namespace helix_csr
