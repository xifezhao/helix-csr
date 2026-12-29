// src/utils/metrics_profiler.h
#pragma once

#include <atomic>
#include <chrono>
#include <string>
#include <iostream>
#include <fstream>
#include <mutex>

namespace helix_csr {
namespace utils {

/**
 * @brief 系统内部性能探针，专门用于收集论文实验部分 (如 Fig 6) 的核心数据
 */
class MetricsProfiler {
public:
    static MetricsProfiler& get_instance() {
        static MetricsProfiler instance;
        return instance;
    }

    // 禁用拷贝与赋值
    MetricsProfiler(const MetricsProfiler&) = delete;
    MetricsProfiler& operator=(const MetricsProfiler&) = delete;

    // ==========================================
    // 📊 1. 摄取性能探针 (Ingestion Metrics)
    // ==========================================
    
    /**
     * @brief 记录成功摄取的边数量 (用于计算吞吐量 Throughput)
     */
    void add_ingested_edges(size_t count) {
        total_ingested_edges_.fetch_add(count, std::memory_order_relaxed);
    }

    /**
     * @brief 记录 Hysteresis Routing 的分流情况
     * @param is_hot 是否被路由到了 Tier-2 的 Micro-log
     */
    void record_routing(bool is_hot) {
        if (is_hot) {
            hot_routed_edges_.fetch_add(1, std::memory_order_relaxed);
        } else {
            cold_routed_edges_.fetch_add(1, std::memory_order_relaxed);
        }
    }

    // ==========================================
    // ⏱️ 2. 延迟探针 (Latency Metrics)
    // ==========================================

    /**
     * @brief 记录单次时序查询 (Temporal Query) 的耗时
     * @param latency_us 耗时 (微秒)
     */
    void record_query_latency(double latency_us) {
        total_queries_.fetch_add(1, std::memory_order_relaxed);
        // 累加耗时以计算平均延迟
        double current_total = total_query_latency_us_.load(std::memory_order_relaxed);
        while (!total_query_latency_us_.compare_exchange_weak(current_total, current_total + latency_us, std::memory_order_relaxed)) {
        }
        
        // 简单记录最大延迟 (用于追踪 P99 长尾延迟)
        double current_max = max_query_latency_us_.load(std::memory_order_relaxed);
        while (latency_us > current_max && 
               !max_query_latency_us_.compare_exchange_weak(current_max, latency_us, std::memory_order_relaxed)) {
            // 自旋更新最大值
        }
    }

    // ==========================================
    // ⚙️ 3. 系统结构探针 (Structural Metrics)
    // ==========================================

    /**
     * @brief 记录后台触发的 Window-level COW 次数
     */
    void record_cow_operation() {
        total_cow_operations_.fetch_add(1, std::memory_order_relaxed);
    }

    // ==========================================
    // 📈 4. 数据导出与报告 (For Fig 6)
    // ==========================================

    /**
     * @brief 打印当前周期的性能快照，格式化为 CSV 供 Python/Gnuplot 绘图
     */
    void dump_snapshot_csv(const std::string& filepath) {
        std::lock_guard<std::mutex> lock(io_mutex_);
        std::ofstream out(filepath, std::ios::app);
        
        auto now = std::chrono::steady_clock::now();
        double elapsed_sec = std::chrono::duration<double>(now - start_time_).count();
        
        uint64_t ingested = total_ingested_edges_.load(std::memory_order_relaxed);
        uint64_t queries = total_queries_.load(std::memory_order_relaxed);
        double avg_latency = queries > 0 ? total_query_latency_us_.load(std::memory_order_relaxed) / queries : 0.0;
        double max_latency = max_query_latency_us_.load(std::memory_order_relaxed);
        
        // 格式: Time(s), Throughput(edges/s), AvgQueryLatency(us), MaxQueryLatency(us), COW_Count
        out << elapsed_sec << ","
            << (ingested / elapsed_sec) << ","
            << avg_latency << ","
            << max_latency << ","
            << total_cow_operations_.load(std::memory_order_relaxed) << "\n";
    }

    /**
     * @brief 重置探针 (用于多轮 Benchmark)
     */
    void reset() {
        total_ingested_edges_.store(0);
        hot_routed_edges_.store(0);
        cold_routed_edges_.store(0);
        total_queries_.store(0);
        total_query_latency_us_.store(0.0);
        max_query_latency_us_.store(0.0);
        total_cow_operations_.store(0);
        start_time_ = std::chrono::steady_clock::now();
    }

    uint64_t get_hot_routed_edges() const { return hot_routed_edges_.load(std::memory_order_relaxed); }
    uint64_t get_cold_routed_edges() const { return cold_routed_edges_.load(std::memory_order_relaxed); }
    uint64_t get_total_ingested_edges() const { return total_ingested_edges_.load(std::memory_order_relaxed); }

private:
    MetricsProfiler() { reset(); }

    // 吞吐量与路由统计
    std::atomic<uint64_t> total_ingested_edges_;
    std::atomic<uint64_t> hot_routed_edges_;
    std::atomic<uint64_t> cold_routed_edges_;

    // 延迟统计
    std::atomic<uint64_t> total_queries_;
    std::atomic<double> total_query_latency_us_;
    std::atomic<double> max_query_latency_us_;

    // 后台开销统计
    std::atomic<uint64_t> total_cow_operations_;

    // 时间基准与 IO 锁
    std::chrono::time_point<std::chrono::steady_clock> start_time_;
    std::mutex io_mutex_;
};

} // namespace utils
} // namespace helix_csr
