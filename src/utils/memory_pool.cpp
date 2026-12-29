// src/utils/memory_pool.cpp
#include "memory_pool.h"
#include <cstdlib>

namespace helix_csr {
namespace utils {

MemoryPool& MemoryPool::get_instance() {
    static MemoryPool instance;
    return instance;
}

MemoryPool::MemoryPool() 
    : total_allocated_bytes_(0), effective_edge_count_(0) {
    pma_free_list_.reserve(1024); // 预分配一定的空闲槽位
}

MemoryPool::~MemoryPool() {
    // 析构时真正将内存还给操作系统
    for (void* ptr : pma_free_list_) {
        std::free(ptr);
    }
}

void* MemoryPool::allocate(size_t size, size_t alignment) {
    // 1. 尝试从空闲链表中快速复用 (针对 PMAWindow 的特化优化)
    if (size == PMA_WINDOW_BYTES) {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        if (!pma_free_list_.empty()) {
            void* ptr = pma_free_list_.back();
            pma_free_list_.pop_back();
            return ptr;
        }
    }

    // 2. 如果池中没有可用块，则向 OS 申请对齐内存
    void* ptr = std::aligned_alloc(alignment, size);
    if (ptr) {
        // 只有真正向 OS 申请内存时，才增加物理分配计数
        total_allocated_bytes_.fetch_add(size, std::memory_order_relaxed);
    }
    return ptr;
}

void MemoryPool::deallocate(void* ptr, size_t size) {
    if (!ptr) return;
    
    // 1. 如果是标准的 PMAWindow 大小，放入空闲链表复用
    if (size == PMA_WINDOW_BYTES) {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        pma_free_list_.push_back(ptr);
    } else {
        // 2. 非标准大小（如超大顶点目录），直接释放
        std::free(ptr);
        total_allocated_bytes_.fetch_sub(size, std::memory_order_relaxed);
    }
}

void MemoryPool::add_effective_edges(size_t count) {
    effective_edge_count_.fetch_add(count, std::memory_order_relaxed);
}

void MemoryPool::remove_effective_edges(size_t count) {
    effective_edge_count_.fetch_sub(count, std::memory_order_relaxed);
}

float MemoryPool::get_redundancy_ratio() const {
    size_t effective_bytes = effective_edge_count_.load(std::memory_order_relaxed) * EDGE_SIZE;
    
    // 防止除零异常
    if (effective_bytes == 0) return 1.0f;
    
    size_t total_bytes = total_allocated_bytes_.load(std::memory_order_relaxed);
    
    return static_cast<float>(total_bytes) / static_cast<float>(effective_bytes);
}

} // namespace utils
} // namespace helix_csr
