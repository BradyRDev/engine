#ifndef ENGINE_CHASE_LEV_DEQUE_H_
#define ENGINE_CHASE_LEV_DEQUE_H_

#include <atomic>

#include <core/types.h>
#include <core/assert.h>
#include <core/memory.h>
#include <core/bit_util.h>
#include <core/thread_util.h>

#include <engine_job_system/job_types.h>

namespace ENGINE {

    // ------------------------------------------------------------
    // Chase–Lev Work-Stealing Deque (Lock-Free)
    //
    // Owner thread:
    //   - PushBottom
    //   - PopBottom  (LIFO)
    //
    // Thief threads:
    //   - StealTop   (FIFO)
    //
    // Fixed capacity ring buffer (power-of-two). No resizing.
    // If full, PushBottom returns false (caller can spill to global inject queue).
    // ------------------------------------------------------------

    struct alignas(Core::kCacheLineBytes) ChaseLevDeque {
        Core::Allocator* alloc = nullptr;

        Core::u32 capacity = 0;  // power-of-two
        Core::u32 mask = 0;      // capacity - 1
        Job* buffer = nullptr;

        // Thieves coordinate via top; owner updates bottom.
        alignas(Core::kCacheLineBytes) std::atomic<Core::u32> top{ 0 };
        alignas(Core::kCacheLineBytes) std::atomic<Core::u32> bottom{ 0 };
    };

    inline bool ChaseLev_Init(ChaseLevDeque& d, Core::Allocator* alloc, Core::u32 capacity) {
        CORE_ASSERT(d.buffer == nullptr && "ChaseLev_Init called twice without Shutdown");

        if(!alloc)
            alloc = Core::GetDefaultAllocator();
        CORE_ASSERT(alloc);

        if(capacity < 2)
            capacity = 2;
        capacity = static_cast<Core::u32>(Core::NextPow2(static_cast<Core::u64>(capacity)));

        d.alloc = alloc;
        d.capacity = capacity;
        d.mask = capacity - 1;

        const Core::u64 bytes = (Core::u64)d.capacity * sizeof(Job);
        d.buffer = (Job*)Alloc(d.alloc, bytes, Core::kCacheLineBytes);
        if(!d.buffer)
            return false;

        d.top.store(0, std::memory_order_relaxed);
        d.bottom.store(0, std::memory_order_relaxed);
        return true;
    }

    inline void ChaseLev_Shutdown(ChaseLevDeque& d) {
        if(d.buffer) {
            const Core::u64 bytes = (Core::u64)d.capacity * sizeof(Job);
            Free(d.alloc, d.buffer, bytes, Core::kCacheLineBytes);
            d.buffer = nullptr;
        }
        d.alloc = nullptr;
        d.capacity = 0;
        d.mask = 0;
        d.top.store(0, std::memory_order_relaxed);
        d.bottom.store(0, std::memory_order_relaxed);
    }

    /// Owner-only: push a job onto the bottom.
    /// Returns false if full.
    inline bool ChaseLev_PushBottom(ChaseLevDeque& d, const Job& j) {
        CORE_ASSERT(d.buffer && d.capacity);
        CORE_ASSERT(Core::IsPow2(d.capacity));

        const Core::u32 b = d.bottom.load(std::memory_order_relaxed);
        const Core::u32 t = d.top.load(std::memory_order_acquire);

        const Core::u32 size = b - t;
        if(size >= d.capacity)
            return false;

        d.buffer[b & d.mask] = j;
        d.bottom.store(b + 1, std::memory_order_release);
        return true;
    }

    /// Owner-only: pop from bottom (LIFO). Returns false if empty.
    inline bool ChaseLev_PopBottom(ChaseLevDeque& d, Job& out) {
        CORE_ASSERT(d.buffer && d.capacity);
        CORE_ASSERT(Core::IsPow2(d.capacity));

        Core::u32 b = d.bottom.load(std::memory_order_relaxed);
        Core::u32 t = d.top.load(std::memory_order_acquire);

        // Empty?
        if(b == t)
            return false;

        b = b - 1;
        d.bottom.store(b, std::memory_order_relaxed);

        std::atomic_thread_fence(std::memory_order_seq_cst);

        t = d.top.load(std::memory_order_acquire);
        const Core::u32 size = b - t;

        // If a thief stole the last job between our empty check and decrement,
        // we can observe b < t logically; handle by restoring.
        if((Core::i32)size < 0) {
            d.bottom.store(b + 1, std::memory_order_relaxed);
            return false;
        }

        out = d.buffer[b & d.mask];

        if(size == 0) {
            Core::u32 expected = t;
            if(!d.top.compare_exchange_strong(
                expected, t + 1,
                std::memory_order_seq_cst,
                std::memory_order_relaxed)) {

                // Thief won. Restore bottom.
                d.bottom.store(b + 1, std::memory_order_relaxed);
                return false;
            }

            // We won last element; restore bottom to empty.
            d.bottom.store(b + 1, std::memory_order_relaxed);
        }

        return true;
    }

    /// Thief-only: steal from top (FIFO). Returns false if empty.
    inline bool ChaseLev_StealTop(ChaseLevDeque& d, Job& out) {
        CORE_ASSERT(d.buffer && d.capacity);
        CORE_ASSERT(Core::IsPow2(d.capacity));

        Core::SpinWait sw;

        for(;;) {
            const Core::u32 t = d.top.load(std::memory_order_acquire);

            std::atomic_thread_fence(std::memory_order_seq_cst);

            const Core::u32 b = d.bottom.load(std::memory_order_acquire);

            const Core::u32 size = b - t;
            if((Core::i32)size <= 0) return false;

            out = d.buffer[t & d.mask];

            Core::u32 expected = t;
            if(d.top.compare_exchange_weak(
                expected, t + 1,
                std::memory_order_seq_cst,
                std::memory_order_relaxed)) {
                return true;
            }

            sw.Pause();
        }
    }

}

#endif