#include "hysteresis_router.h"
#include <algorithm>
#include <cmath>

namespace helix_csr {

HysteresisRouter::HysteresisRouter(const HelixConfig& config)
    : config_(config) {}

StorageTier HysteresisRouter::route(VertexEntry& entry, uint32_t current_bucket, EngineStats& stats) const {
    if (config_.routing_mode == RoutingMode::PMA_ONLY) {
        stats.cold_routed.fetch_add(1, std::memory_order_relaxed);
        return StorageTier::TIER1_COLD;
    }
    if (config_.routing_mode == RoutingMode::FIXED_LOG_PMA) {
        stats.hot_routed.fetch_add(1, std::memory_order_relaxed);
        return StorageTier::TIER2_HOT;
    }

    // Update EWMA ingestion rate for this vertex
    const float alpha = static_cast<float>(config_.ewma_alpha);
    if (current_bucket > entry.last_bucket) {
        uint32_t delta = std::min<uint32_t>(current_bucket - entry.last_bucket, 16U);
        float updated = alpha * static_cast<float>(entry.window_updates) + (1.0f - alpha) * entry.ewma_rate;
        if (delta > 1) {
            updated *= std::pow(1.0f - alpha, static_cast<float>(delta - 1));
        }
        entry.ewma_rate = updated;
        entry.window_updates = 1;
        entry.last_bucket = current_bucket;
    } else {
        entry.window_updates += 1;
    }

    const double effective_rate = std::max(
        static_cast<double>(entry.ewma_rate),
        static_cast<double>(entry.window_updates));

    bool prev_hot = entry.is_hot;
    bool next_hot = prev_hot;

    if (config_.routing_mode == RoutingMode::NO_HYSTERESIS) {
        // Single-threshold mode (ablation: prone to oscillation around theta_hot)
        next_hot = (effective_rate >= config_.theta_hot);
    } else {
        // FULL_HELIX: Dual-threshold hysteresis state machine (theta_hot > theta_cold)
        if (!prev_hot) {
            if (effective_rate >= config_.theta_hot) {
                next_hot = true;
            }
        } else {
            if (effective_rate < config_.theta_cold) {
                next_hot = false;
            }
        }
    }

    if (next_hot != prev_hot) {
        entry.is_hot = next_hot;
        stats.tier_transitions.fetch_add(1, std::memory_order_relaxed);
    }

    if (next_hot) {
        stats.hot_routed.fetch_add(1, std::memory_order_relaxed);
        return StorageTier::TIER2_HOT;
    } else {
        stats.cold_routed.fetch_add(1, std::memory_order_relaxed);
        return StorageTier::TIER1_COLD;
    }
}

} // namespace helix_csr
