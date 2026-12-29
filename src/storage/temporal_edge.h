#pragma once

#include <cstdint>

namespace helix_csr {
namespace storage {

// Compact 24-byte temporal edge record.
// Unifies unique edge_id with the globally monotonic commit sequence number (seq),
// eliminating redundant 8B edge_id storage while preserving O(1) DelIndex lookup
// and strict decoupling between application event time (tau) and commit order (seq).
struct TemporalEdge {
    uint64_t seq;        // Globally unique monotonic commit sequence (also key in DelIndex)
    uint64_t timestamp;  // Application event timestamp tau (may arrive out-of-order)
    uint32_t target_id;  // Destination vertex ID
    float weight;        // Edge weight (used by weighted analytics such as SSSP)
};

static_assert(sizeof(TemporalEdge) == 24, "TemporalEdge must be 24 bytes");

inline bool temporal_edge_less(const TemporalEdge& a, const TemporalEdge& b) {
    if (a.timestamp != b.timestamp) return a.timestamp < b.timestamp;
    if (a.target_id != b.target_id) return a.target_id < b.target_id;
    return a.seq < b.seq;
}

} // namespace storage
} // namespace helix_csr
