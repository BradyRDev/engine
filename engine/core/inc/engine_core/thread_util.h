#ifndef ENGINE_THREAD_UTIL_H_
#define ENGINE_THREAD_UTIL_H_

#include <engine_core/types.h>

#include <atomic>

#if defined(_MSC_VER)
#include <immintrin.h> // _mm_pause
#endif

/// @file thread_util.h
/// @ingroup module_engine_core
/// Threading and concurrency-adjacent utilities (platform-agnostic).
///
/// Notes:
/// - This header intentionally avoids OS-specific includes (Win32/pthreads).
/// - Higher-level primitives (threads, semaphores, condition vars) should live in platform/job_system.
namespace ENGINE {

    /// Assumed cache line size for alignment/padding.
    /// 64 bytes is standard on modern x86/x64 CPUs.
    constexpr u32 kCacheLineBytes = 64;

    /// Pad a struct/field to a cache line boundary.
    template<u32 N>
    struct alignas(kCacheLineBytes) CacheLinePad {
        u8 bytes[N];
    };

    /// CPU relax/pause primitive for spin-wait loops.
    ///
    /// This reduces power consumption and improves performance on hyper-threaded cores
    /// compared to a tight empty loop.
    inline void CpuRelax() {
#if defined(_MSC_VER)
        _mm_pause();
#elif defined(__i386__) || defined(__x86_64__)
        __asm__ __volatile__("pause");
#else
        // Fallback: nothing (still correct, just less friendly to CPU)
#endif
    }

    struct SpinLock {
        std::atomic_flag flag = ATOMIC_FLAG_INIT;

        void lock() {
            while(flag.test_and_set(std::memory_order_acquire)) {
                CpuRelax();
            }
        }

        void unlock() {
            flag.clear(std::memory_order_release);
        }
    };

    struct SpinLockGuard {
        SpinLock& l;
        explicit SpinLockGuard(SpinLock& lock) : l(lock) { l.lock(); }
        ~SpinLockGuard() { l.unlock(); }
    };

    /// Simple exponential-ish backoff helper for lock-free contention.
    ///
    /// Platform-agnostic: uses only CpuRelax().
    /// Callers can optionally add OS-level yielding/sleeping outside core code.
    struct SpinWait {
        u32 count = 0;

        inline void Reset() { count = 0; }

        inline void Pause() {
            // Do a few relax instructions; ramp up as contention increases.
            // These constants are intentionally conservative and can be tuned later.
            u32 iters = 1u;
            if(count < 8) iters = 1u;
            else if(count < 16) iters = 2u;
            else if(count < 24) iters = 4u;
            else iters = 8u;

            for(u32 i = 0; i < iters; ++i)
                CpuRelax();

            ++count;
        }
    };

    /// Return the current OS thread id (stable for the lifetime of the thread).
    /// Implemented per-platform in engine_core/src/*.
    u32 ThreadId();

    /// Set a human-readable thread name for debuggers/profilers.
    /// On unsupported platforms this can be a no-op.
    void ThreadSetName(const wchar_t* name);

} // namespace ENGINE

#endif