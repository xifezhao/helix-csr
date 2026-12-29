#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/resource.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace helix_csr {

enum class RoutingMode : uint8_t {
    FULL_HELIX = 0,     // Dual-threshold EWMA hysteresis routing (default)
    PMA_ONLY = 1,       // Ablation: all updates go directly to Tier-1 Chunked PMA
    FIXED_LOG_PMA = 2,  // Ablation: static log buffering for all updates + background merge
    NO_HYSTERESIS = 3   // Ablation: single-threshold routing (theta_hot == theta_cold)
};

inline const char* routing_mode_name(RoutingMode mode) {
    switch (mode) {
        case RoutingMode::FULL_HELIX: return "full_helix";
        case RoutingMode::PMA_ONLY: return "pma_only";
        case RoutingMode::FIXED_LOG_PMA: return "fixed_log_pma";
        case RoutingMode::NO_HYSTERESIS: return "no_hysteresis";
    }
    return "unknown";
}

struct HelixConfig {
    RoutingMode routing_mode = RoutingMode::FULL_HELIX;
    double theta_hot = 16.0;            // Activation threshold (Cold -> Hot) per logical bucket
    double theta_cold = 4.0;            // Deactivation threshold (Hot -> Cold) per logical bucket
    double ewma_alpha = 0.3;            // EWMA smoothing factor
    size_t chunk_capacity = 256;        // Max capacity per Tier-1 PMA chunk before split
    size_t initial_chunk_capacity = 4;  // Compact adaptive initial capacity for sparse tail vertices
    size_t micro_log_capacity = 128;    // Capacity per Tier-2 MicroLog segment
    size_t merge_batch_threshold = 4;   // Closed segments triggering background merge (4 * 128 = 512 edges)
    size_t num_merger_threads = 2;      // Background merger thread pool size
    bool enable_bit_index = false;      // Optional Fenwick tree (BIT) for global rank queries
    bool enable_temporal_fence = true;  // Dual-axis [tau_min, tau_max] chunk fence pruning
    bool collect_detailed_stats = false;// Enable fine-grained contention/shift profiling
};

struct EngineStats {
    std::atomic<uint64_t> total_inserts{0};
    std::atomic<uint64_t> total_deletes{0};
    std::atomic<uint64_t> hot_routed{0};
    std::atomic<uint64_t> cold_routed{0};
    std::atomic<uint64_t> tier_transitions{0};
    std::atomic<uint64_t> pma_elements_copied{0};
    std::atomic<uint64_t> pma_cow_updates{0};
    std::atomic<uint64_t> pma_chunk_splits{0};
    std::atomic<uint64_t> bg_merges{0};
    std::atomic<uint64_t> bg_merged_edges{0};
    std::atomic<uint64_t> bg_compacted_tombstones{0};
    std::atomic<uint64_t> del_index_reclaimed{0};
    std::atomic<uint64_t> lock_contention_spins{0};
    std::atomic<uint64_t> lock_wait_ns{0};
    std::atomic<uint64_t> fence_chunks_scanned{0};
    std::atomic<uint64_t> fence_chunks_pruned{0};
    std::atomic<uint64_t> bit_updates{0};

    void reset() {
        total_inserts.store(0, std::memory_order_relaxed);
        total_deletes.store(0, std::memory_order_relaxed);
        hot_routed.store(0, std::memory_order_relaxed);
        cold_routed.store(0, std::memory_order_relaxed);
        tier_transitions.store(0, std::memory_order_relaxed);
        pma_elements_copied.store(0, std::memory_order_relaxed);
        pma_cow_updates.store(0, std::memory_order_relaxed);
        pma_chunk_splits.store(0, std::memory_order_relaxed);
        bg_merges.store(0, std::memory_order_relaxed);
        bg_merged_edges.store(0, std::memory_order_relaxed);
        bg_compacted_tombstones.store(0, std::memory_order_relaxed);
        del_index_reclaimed.store(0, std::memory_order_relaxed);
        lock_contention_spins.store(0, std::memory_order_relaxed);
        lock_wait_ns.store(0, std::memory_order_relaxed);
        fence_chunks_scanned.store(0, std::memory_order_relaxed);
        fence_chunks_pruned.store(0, std::memory_order_relaxed);
        bit_updates.store(0, std::memory_order_relaxed);
    }
};

struct ProcessMemoryInfo {
    uint64_t rss_bytes = 0;  // Current Resident Set Size (VmRSS)
    uint64_t hwm_bytes = 0;  // Peak Resident Set Size (VmHWM)
};

inline ProcessMemoryInfo get_process_memory_info() {
    ProcessMemoryInfo info;
#if defined(__linux__)
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            uint64_t kb = 0;
            iss >> kb;
            info.rss_bytes = kb * 1024ULL;
        } else if (line.rfind("VmHWM:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            uint64_t kb = 0;
            iss >> kb;
            info.hwm_bytes = kb * 1024ULL;
        }
    }
#elif defined(__APPLE__)
    mach_task_basic_info_data_t task_info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (::task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                    reinterpret_cast<task_info_t>(&task_info), &count) == KERN_SUCCESS) {
        info.rss_bytes = task_info.resident_size;
        info.hwm_bytes = task_info.resident_size_max;
    }
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        if (static_cast<uint64_t>(ru.ru_maxrss) > info.hwm_bytes) {
            info.hwm_bytes = static_cast<uint64_t>(ru.ru_maxrss);
        }
    }
#endif
    return info;
}

} // namespace helix_csr
