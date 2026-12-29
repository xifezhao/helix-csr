#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif

namespace helix_csr {
namespace utils {

inline void cpu_relax() {
#if defined(__x86_64__) || defined(_M_X64)
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield" ::: "memory");
#else
    std::this_thread::yield();
#endif
}

class TTASSpinLock {
public:
    TTASSpinLock() = default;
    TTASSpinLock(const TTASSpinLock&) = delete;
    TTASSpinLock& operator=(const TTASSpinLock&) = delete;

    void lock() {
        while (true) {
            if (!locked_.exchange(true, std::memory_order_acquire)) {
                return;
            }
            while (locked_.load(std::memory_order_relaxed)) {
                cpu_relax();
            }
        }
    }

    void lock_profiled(std::atomic<uint64_t>& spins_out, std::atomic<uint64_t>& wait_ns_out) {
        if (!locked_.exchange(true, std::memory_order_acquire)) {
            return;
        }
        auto t0 = std::chrono::steady_clock::now();
        uint64_t spins = 0;
        while (true) {
            while (locked_.load(std::memory_order_relaxed)) {
                ++spins;
                if ((spins & 63U) == 0) {
                    std::this_thread::yield();
                } else {
                    cpu_relax();
                }
            }
            if (!locked_.exchange(true, std::memory_order_acquire)) {
                break;
            }
        }
        auto t1 = std::chrono::steady_clock::now();
        spins_out.fetch_add(spins, std::memory_order_relaxed);
        wait_ns_out.fetch_add(
            static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()),
            std::memory_order_relaxed);
    }

    void unlock() {
        locked_.store(false, std::memory_order_release);
    }

private:
    std::atomic<bool> locked_{false};
};

class SpinLockGuard {
public:
    explicit SpinLockGuard(TTASSpinLock& lock) : lock_(lock) { lock_.lock(); }
    SpinLockGuard(TTASSpinLock& lock, bool profile,
                  std::atomic<uint64_t>& spins, std::atomic<uint64_t>& wait_ns)
        : lock_(lock) {
        if (profile) {
            lock_.lock_profiled(spins, wait_ns);
        } else {
            lock_.lock();
        }
    }
    ~SpinLockGuard() { lock_.unlock(); }

    SpinLockGuard(const SpinLockGuard&) = delete;
    SpinLockGuard& operator=(const SpinLockGuard&) = delete;

private:
    TTASSpinLock& lock_;
};

} // namespace utils
} // namespace helix_csr
