// src/concurrency/atomic_cas.h
#pragma once

#include <atomic>
#include <cassert>
#include <type_traits>

namespace helix_csr {
namespace concurrency {

/**
 * @brief 核心工具类：封装指针级别的原子操作
 * 
 * 在 HELIX-CSR 中，该类主要用于：
 * 1. Window-level COW 完成后的新旧窗口指针替换
 * 2. MicroLog 链表的无锁追加
 */
class AtomicPointerUtil {
public:
    /**
     * @brief 比较并交换 (Compare-And-Swap) 指针
     * 
     * @tparam T 指针指向的类型 (如 PMAWindow, MicroLog)
     * @param atomic_ptr 需要操作的原子指针
     * @param expected 期望的旧值 (如果 CAS 失败，该值会被更新为当前实际值)
     * @param desired 准备写入的新值
     * @return true 如果替换成功; false 如果被其他线程抢占
     * 
     * @note 成功时使用 Release 语义发布新数据，失败时使用 Acquire 语义读取最新状态。
     */
    template <typename T>
    static bool cas_pointer(std::atomic<T*>& atomic_ptr, T*& expected, T* desired) {
        // 使用 compare_exchange_strong 避免伪失败 (Spurious failure)
        // 内存序：成功 -> Release (保证 desired 指向的数据对读者可见)
        //         失败 -> Acquire (获取最新的指针状态)
        return atomic_ptr.compare_exchange_strong(
            expected, 
            desired, 
            std::memory_order_release, 
            std::memory_order_acquire
        );
    }

    /**
     * @brief RCU 安全的指针发布 (Publish)
     * 
     * 适用于单写者 (Single-writer) 场景下的 Window-level COW。
     * 直接将新窗口指针覆盖旧指针，并返回旧指针供 RCU 延迟回收。
     * 
     * @tparam T 指针指向的类型
     * @param atomic_ptr 需要操作的原子指针目录
     * @param new_ptr 已经初始化完毕的新对象指针
     * @return T* 被替换下来的旧对象指针
     */
    template <typename T>
    static T* rcu_publish(std::atomic<T*>& atomic_ptr, T* new_ptr) {
        // exchange 操作原子地写入新值并返回旧值
        // Release 语义确保 new_ptr 内部的数据初始化指令不会被重排到 exchange 之后
        return atomic_ptr.exchange(new_ptr, std::memory_order_release);
    }

    /**
     * @brief RCU 安全的指针读取 (Consume/Acquire)
     * 
     * 供时序查询 (Temporal Queries) 使用，确保读取到的指针及其解引用数据是完整的。
     * 
     * @tparam T 指针指向的类型
     * @param atomic_ptr 需要读取的原子指针
     * @return T* 安全可见的指针
     */
    template <typename T>
    static T* rcu_dereference(const std::atomic<T*>& atomic_ptr) {
        // Acquire 语义与写者的 Release 语义配对，形成 Happens-before 关系
        return atomic_ptr.load(std::memory_order_acquire);
    }
};

} // namespace concurrency
} // namespace helix_csr
