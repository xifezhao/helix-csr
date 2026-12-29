// src/utils/memory_pool.h
#pragma once

#include <atomic>
#include <cstddef>
#include <mutex>
#include <vector>

namespace helix_csr {
namespace utils {

class MemoryPool {
public:
    // 时序边的标准大小，用于计算有效负载
    static constexpr size_t EDGE_SIZE = 16; 
    // PMA 窗口的标准内存块大小 (256 个槽位 * 16 字节 = 4096 字节，正好一个内存页)
    static constexpr size_t PMA_WINDOW_BYTES = 4096; 

    static MemoryPool& get_instance();

    // 禁用拷贝与赋值
    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;

    /**
     * @brief 分配对齐的内存块 (默认 64 字节对齐，契合 CPU Cache Line)
     */
    void* allocate(size_t size, size_t alignment = 64);

    /**
     * @brief 归还内存块至内存池 (由 RCU Manager 在 Grace Period 后调用)
     */
    void deallocate(void* ptr, size_t size);

    /**
     * @brief 统计接口：增加/减少系统中的有效边数量
     * 用于精确计算当前的内存冗余率
     */
    void add_effective_edges(size_t count);
    void remove_effective_edges(size_t count);

    /**
     * @brief 获取当前系统的内存冗余率 (Total Allocated / Effective Payload)
     */
    float get_redundancy_ratio() const;

private:
    MemoryPool();
    ~MemoryPool();

    // 简化的空闲链表，专门用于缓存和复用高频创建的 PMAWindow 内存块
    std::vector<void*> pma_free_list_;
    std::mutex pool_mutex_; // 实际高并发场景下会使用 Thread-local 缓存或无锁队列

    // 核心监控指标
    std::atomic<size_t> total_allocated_bytes_;    // 物理分配的总字节数
    std::atomic<size_t> effective_edge_count_;     // 逻辑上存在的有效边数量
};

} // namespace utils
} // namespace helix_csr
