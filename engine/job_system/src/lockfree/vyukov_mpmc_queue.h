#ifndef ENGINE_VYUKOV_MPMC_QUEUE_H_
#define ENGINE_VYUKOV_MPMC_QUEUE_H_

#include <atomic>
#include <engine_core/types.h>
#include <engine_core/assert.h>
#include <engine_core/memory.h>
#include <engine_core/thread_util.h>
#include <engine_core/bit_util.h>
#include <engine_job_system/job_types.h>

namespace ENGINE {

    // ------------------------------------------------------------
    // Vyukov MPMC Bounded Queue (Lock-Free)
    //
    // - Multi-producer, multi-consumer
    // - Fixed capacity (power-of-two strongly recommended)
    // - Uses per-cell sequence numbers to avoid ABA and enable lock-free progress
    //
    // Notes:
    // - Capacity is normalized to NextPow2(capacity)
    // - Storage is allocated once (Jobs_Init) and freed once (Jobs_Shutdown)
    // - Enqueue returns false when full
    // - Dequeue returns false when empty
    // ------------------------------------------------------------

    struct alignas(kCacheLineBytes) MPMCQueueCell {
        std::atomic<u64> seq;
        Job data;
    };

    struct alignas(kCacheLineBytes) MPMCQueue {
        u32 capacity = 0;  // power-of-two
        u32 mask = 0;      // capacity - 1

        MPMCQueueCell* cells = nullptr;
        Allocator* alloc = nullptr;

        // Separate hot atomics onto their own cache lines to reduce false sharing.
        alignas(kCacheLineBytes) std::atomic<u64> enqueuePos{ 0 };
        alignas(kCacheLineBytes) std::atomic<u64> dequeuePos{ 0 };
    };

    inline bool MPMCQueue_Init(MPMCQueue& q, Allocator* alloc, u32 capacity) {
        if(!alloc) 
            alloc = GetDefaultAllocator();

        ENGINE_ASSERT(alloc != nullptr);

        // Normalize to power-of-two. Ensure minimum reasonable size.
        if(capacity < 2) capacity = 2;
        capacity = NextPow2(capacity);

        q.alloc = alloc;
        q.capacity = capacity;
        q.mask = capacity - 1;

        // Align the cell array to a cache line for better performance.
        q.cells = AllocT<MPMCQueueCell>(q.alloc, q.capacity, kCacheLineBytes);
        if(!q.cells)
            return false;

        // Initialize sequence numbers.
        // For an empty queue, cell[i].seq = i.
        for(u32 i = 0; i < q.capacity; ++i) {
            q.cells[i].seq.store((u64)i, std::memory_order_relaxed);
            // Job doesn't need initialization; written before publishing seq for enqueue.
        }

        q.enqueuePos.store(0, std::memory_order_relaxed);
        q.dequeuePos.store(0, std::memory_order_relaxed);

        return true;
    }

    inline void MPMCQueue_Shutdown(MPMCQueue& q) {
        if(q.cells) {
            FreeT(q.alloc, q.cells, q.capacity);
            q.cells = nullptr;
        }
        q.capacity = 0;
        q.mask = 0;
        q.alloc = nullptr;
        q.enqueuePos.store(0, std::memory_order_relaxed);
        q.dequeuePos.store(0, std::memory_order_relaxed);
    }

    inline bool MPMCQueue_Enqueue(MPMCQueue& q, const Job& job) {
        ENGINE_ASSERT(q.cells != nullptr);
        ENGINE_ASSERT(q.capacity != 0);
        ENGINE_ASSERT(IsPow2(q.capacity));

        SpinWait sw;

        for(;;) {
            u64 pos = q.enqueuePos.load(std::memory_order_relaxed);
            MPMCQueueCell* cell = &q.cells[(u32)(pos & q.mask)];

            u64 seq = cell->seq.load(std::memory_order_acquire);
            i64 diff = (i64)seq - (i64)pos;

            if(diff == 0) {
                // Slot is available; try to claim it by advancing enqueuePos.
                if(q.enqueuePos.compare_exchange_weak(
                    pos, pos + 1,
                    std::memory_order_acq_rel,
                    std::memory_order_relaxed)) {

                    // We own this slot now. Publish data, then publish seq.
                    cell->data = job;
                    cell->seq.store(pos + 1, std::memory_order_release);
                    return true;
                }
                // CAS failed; retry
            }
            else if(diff < 0) {
                // seq < pos => queue is full at this slot
                return false;
            }
            else {
                // Another producer is in-flight; retry
            }

            sw.Pause();
        }
    }

    inline bool MPMCQueue_Dequeue(MPMCQueue& q, Job& outJob) {
        ENGINE_ASSERT(q.cells != nullptr);
        ENGINE_ASSERT(q.capacity != 0);
        ENGINE_ASSERT(IsPow2(q.capacity));

        SpinWait sw;

        for(;;) {
            u64 pos = q.dequeuePos.load(std::memory_order_relaxed);
            MPMCQueueCell* cell = &q.cells[(u32)(pos & q.mask)];

            u64 seq = cell->seq.load(std::memory_order_acquire);
            i64 diff = (i64)seq - (i64)(pos + 1);

            if(diff == 0) {
                // Slot is ready; try to claim it by advancing dequeuePos.
                if(q.dequeuePos.compare_exchange_weak(
                    pos, pos + 1,
                    std::memory_order_acq_rel,
                    std::memory_order_relaxed)) {

                    // We own this slot now. Read data, then mark slot free for next cycle.
                    outJob = cell->data;
                    cell->seq.store(pos + (u64)q.capacity, std::memory_order_release);
                    return true;
                }
                // CAS failed; retry
            }
            else if(diff < 0) {
                // seq < pos+1 => queue empty at this slot
                return false;
            }
            else {
                // Another consumer is in-flight; retry
            }

            sw.Pause();
        }
    }

}

#endif