#include "del_index.h"
#include <mutex>

namespace helix_csr {
namespace concurrency {

void DelIndex::mark_deleted(uint64_t edge_id, uint64_t del_seq) {
    auto& shard = shards_[shard_index(edge_id)];
    std::unique_lock<std::shared_mutex> lock(shard.mutex);
    auto [it, inserted] = shard.map.emplace(edge_id, del_seq);
    if (inserted) {
        active_tombstones_.fetch_add(1, std::memory_order_release);
    } else if (del_seq < it->second) {
        it->second = del_seq;
    }
}

bool DelIndex::is_visible(uint64_t edge_id, uint64_t snapshot_seq) const {
    if (active_tombstones_.load(std::memory_order_acquire) == 0) {
        return true;
    }
    const auto& shard = shards_[shard_index(edge_id)];
    std::shared_lock<std::shared_mutex> lock(shard.mutex);
    auto it = shard.map.find(edge_id);
    if (it == shard.map.end()) {
        return true;
    }
    return it->second > snapshot_seq;
}

uint64_t DelIndex::get_del_seq(uint64_t edge_id) const {
    if (active_tombstones_.load(std::memory_order_acquire) == 0) {
        return NOT_DELETED;
    }
    const auto& shard = shards_[shard_index(edge_id)];
    std::shared_lock<std::shared_mutex> lock(shard.mutex);
    auto it = shard.map.find(edge_id);
    return (it == shard.map.end()) ? NOT_DELETED : it->second;
}

size_t DelIndex::erase_reclaimed(const std::vector<uint64_t>& edge_ids) {
    size_t erased = 0;
    for (uint64_t id : edge_ids) {
        auto& shard = shards_[shard_index(id)];
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        erased += shard.map.erase(id);
    }
    if (erased > 0) {
        active_tombstones_.fetch_sub(erased, std::memory_order_release);
    }
    return erased;
}

} // namespace concurrency
} // namespace helix_csr
