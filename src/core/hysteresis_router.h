#pragma once

#include "vertex_dir.h"
#include "../utils/config.h"
#include <cstdint>

namespace helix_csr {

enum class StorageTier : uint8_t {
    TIER1_COLD = 0, // Direct write to Chunked PMA
    TIER2_HOT  = 1  // O(1) append to MicroLog
};

class HysteresisRouter {
public:
    explicit HysteresisRouter(const HelixConfig& config);
    ~HysteresisRouter() = default;

    // Called under VertexEntry::write_lock.
    // Updates EWMA hotness rate and returns target tier according to config_.routing_mode.
    StorageTier route(VertexEntry& entry, uint32_t current_bucket, EngineStats& stats) const;

private:
    HelixConfig config_;
};

} // namespace helix_csr
