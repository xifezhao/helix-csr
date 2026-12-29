#pragma once

#include "../storage/chunked_pma.h"
#include "../storage/micro_log.h"
#include "../utils/spinlock.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace helix_csr {

// Compact 48-byte (or 64-byte aligned) Tier-0 Vertex Directory Entry.
// Stores atomic ChunkDirectory* directly (eliminating 26M wrapper heap allocations on Twitter).
struct alignas(64) VertexEntry {
    std::atomic<storage::ChunkDirectory*> pma_dir{nullptr};
    std::atomic<storage::MicroLog*>       log_head{nullptr};
    std::atomic<uint32_t> degree{0};
    std::atomic<bool>     merge_scheduled{false};
    std::atomic<uint16_t> closed_segments{0};

    utils::TTASSpinLock write_lock;
    uint32_t window_updates{0};
    uint32_t last_bucket{0};
    float    ewma_rate{0.0f};
    bool     is_hot{false};
};

class VertexDirectory {
public:
    explicit VertexDirectory(size_t max_vertices);
    ~VertexDirectory();

    VertexDirectory(const VertexDirectory&) = delete;
    VertexDirectory& operator=(const VertexDirectory&) = delete;

    size_t size() const { return entries_.size(); }

    VertexEntry& entry(uint32_t vid) { return entries_[vid]; }
    const VertexEntry& entry(uint32_t vid) const { return entries_[vid]; }

    storage::ChunkDirectory* get_pma_dir(uint32_t vid) const {
        return entries_[vid].pma_dir.load(std::memory_order_acquire);
    }

    storage::MicroLog* get_micro_log(uint32_t vid) const {
        return entries_[vid].log_head.load(std::memory_order_acquire);
    }

    uint32_t get_degree(uint32_t vid) const {
        return entries_[vid].degree.load(std::memory_order_relaxed);
    }

private:
    std::vector<VertexEntry> entries_;
};

} // namespace helix_csr
