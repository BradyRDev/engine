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

    struct alignas(Thread::kCacheLineBytes) ChaseLevDeque {
        Memory::Allocator* alloc = nullptr;

        u32 capacity = 0;  // power-of-two
        u32 mask = 0;      // capacity - 1
        Job* buffer = nullptr;

        // Thieves coordinate via top; owner updates bottom.
        alignas(Thread::kCacheLineBytes) std::atomic<u32> top{ 0 };
        alignas(Thread::kCacheLineBytes) std::atomic<u32> bottom{ 0 };
    };

    inline bool ChaseLev_Init(ChaseLevDeque& d, Memory::Allocator* alloc, u32 capacity) {
        CORE_ASSERT(d.buffer == nullptr && "ChaseLev_Init called twice without Shutdown");

        if(!alloc)
            alloc = Memory::GetDefaultAllocator();
        CORE_ASSERT(alloc);

        if(capacity < 2)
            capacity = 2;
        capacity = static_cast<u32>(Bit::NextPow2(static_cast<u64>(capacity)));

        d.alloc = alloc;
        d.capacity = capacity;
        d.mask = capacity - 1;

        const u64 bytes = (u64)d.capacity * sizeof(Job);
        d.buffer = (Job*)Alloc(d.alloc, bytes, Thread::kCacheLineBytes);
        if(!d.buffer)
            return false;

        d.top.store(0, std::memory_order_relaxed);
        d.bottom.store(0, std::memory_order_relaxed);
        return true;
    }

    inline void ChaseLev_Shutdown(ChaseLevDeque& d) {
        if(d.buffer) {
            const u64 bytes = (u64)d.capacity * sizeof(Job);
            Free(d.alloc, d.buffer, bytes, Thread::kCacheLineBytes);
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
        CORE_ASSERT(Bit::IsPow2(d.capacity));

        const u32 b = d.bottom.load(std::memory_order_relaxed);
        const u32 t = d.top.load(std::memory_order_acquire);

        const u32 size = b - t;
        if(size >= d.capacity)
            return false;

        d.buffer[b & d.mask] = j;
        d.bottom.store(b + 1, std::memory_order_release);
        return true;
    }

    /// Owner-only: pop from bottom (LIFO). Returns false if empty.
    inline bool ChaseLev_PopBottom(ChaseLevDeque& d, Job& out) {
        CORE_ASSERT(d.buffer && d.capacity);
        CORE_ASSERT(Bit::IsPow2(d.capacity));

        u32 b = d.bottom.load(std::memory_order_relaxed);
        u32 t = d.top.load(std::memory_order_acquire);

        // Empty?
        if(b == t)
            return false;

        b = b - 1;
        d.bottom.store(b, std::memory_order_relaxed);

        std::atomic_thread_fence(std::memory_order_seq_cst);

        t = d.top.load(std::memory_order_acquire);
        const u32 size = b - t;

        // If a thief stole the last job between our empty check and decrement,
        // we can observe b < t logically; handle by restoring.
        if((i32)size < 0) {
            d.bottom.store(b + 1, std::memory_order_relaxed);
            return false;
        }

        out = d.buffer[b & d.mask];

        if(size == 0) {
            u32 expected = t;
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
        CORE_ASSERT(Bit::IsPow2(d.capacity));

        Thread::SpinWait sw;

        for(;;) {
            const u32 t = d.top.load(std::memory_order_acquire);

            std::atomic_thread_fence(std::memory_order_seq_cst);

            const u32 b = d.bottom.load(std::memory_order_acquire);

            const u32 size = b - t;
            if((i32)size <= 0) return false;

            out = d.buffer[t & d.mask];

            u32 expected = t;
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