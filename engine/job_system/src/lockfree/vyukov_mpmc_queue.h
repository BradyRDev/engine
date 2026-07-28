#ifndef ENGINE_VYUKOV_MPMC_QUEUE_H_
#define ENGINE_VYUKOV_MPMC_QUEUE_H_

#include <atomic>
#include <core/types.h>
#include <core/assert.h>
#include <core/memory.h>
#include <core/thread_util.h>
#include <core/bit_util.h>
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

    struct alignas(Core::kCacheLineBytes) MPMCQueueCell {
        std::atomic<Core::u64> seq;
        Job data;
    };

    struct alignas(Core::kCacheLineBytes) MPMCQueue {
        Core::u32 capacity = 0;  // power-of-two
        Core::u32 mask = 0;      // capacity - 1

        MPMCQueueCell* cells = nullptr;
        Core::Allocator* alloc = nullptr;

        // Separate hot atomics onto their own cache lines to reduce false sharing.
        alignas(Core::kCacheLineBytes) std::atomic<Core::u64> enqueuePos{ 0 };
        alignas(Core::kCacheLineBytes) std::atomic<Core::u64> dequeuePos{ 0 };
    };

    inline bool MPMCQueue_Init(MPMCQueue& q, Core::Allocator* alloc, Core::u32 capacity) {
        if(!alloc) 
            alloc = Core::GetDefaultAllocator();

        CORE_ASSERT(alloc != nullptr);

        // Normalize to power-of-two. Ensure minimum reasonable size.
        if(capacity < 2) capacity = 2;
        capacity = Core::NextPow2(capacity);

        q.alloc = alloc;
        q.capacity = capacity;
        q.mask = capacity - 1;

        // Align the cell array to a cache line for better performance.
        q.cells = AllocT<MPMCQueueCell>(q.alloc, q.capacity, Core::kCacheLineBytes);
        if(!q.cells)
            return false;

        // Initialize sequence numbers.
        // For an empty queue, cell[i].seq = i.
        for(Core::u32 i = 0; i < q.capacity; ++i) {
            q.cells[i].seq.store((Core::u64)i, std::memory_order_relaxed);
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
        CORE_ASSERT(q.cells != nullptr);
        CORE_ASSERT(q.capacity != 0);
        CORE_ASSERT(Core::IsPow2(q.capacity));

        Core::SpinWait sw;

        for(;;) {
            Core::u64 pos = q.enqueuePos.load(std::memory_order_relaxed);
            MPMCQueueCell* cell = &q.cells[(Core::u32)(pos & q.mask)];

            Core::u64 seq = cell->seq.load(std::memory_order_acquire);
            Core::i64 diff = (Core::i64)seq - (Core::i64)pos;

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
        CORE_ASSERT(q.cells != nullptr);
        CORE_ASSERT(q.capacity != 0);
        CORE_ASSERT(Core::IsPow2(q.capacity));

        Core::SpinWait sw;

        for(;;) {
            Core::u64 pos = q.dequeuePos.load(std::memory_order_relaxed);
            MPMCQueueCell* cell = &q.cells[(Core::u32)(pos & q.mask)];

            Core::u64 seq = cell->seq.load(std::memory_order_acquire);
            Core::i64 diff = (Core::i64)seq - (Core::i64)(pos + 1);

            if(diff == 0) {
                // Slot is ready; try to claim it by advancing dequeuePos.
                if(q.dequeuePos.compare_exchange_weak(
                    pos, pos + 1,
                    std::memory_order_acq_rel,
                    std::memory_order_relaxed)) {

                    // We own this slot now. Read data, then mark slot free for next cycle.
                    outJob = cell->data;
                    cell->seq.store(pos + (Core::u64)q.capacity, std::memory_order_release);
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