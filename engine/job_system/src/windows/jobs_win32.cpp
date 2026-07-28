#include <engine_job_system/jobs.h>

#include <core/assert.h>
#include <core/log.h>
#include <core/memory.h>
#include <core/thread_util.h>
#include <core/array.h>
#include <core/alloc_tracking.h>
#include <core/pool_allocator.h>
#include <core/arena.h>

#include <atomic>

#include "../lockfree/vyukov_mpmc_queue.h"
#include "../lockfree/chase_lev_deque.h"

#include <windows.h>
#include <process.h>
#include <corecrt.h>
#include <cstdio>
#include <core/types.h>
#include <engine_job_system/job_config.h>
#include <engine_job_system/job_types.h>

namespace ENGINE {

    // --------------------------
    // TLS worker index
    // --------------------------
    static thread_local u32 t_workerIndex = 0xFFFFFFFFu;
    static constexpr u32 kWaitInfinite = 0xFFFFFFFFu; // same as Win32 INFINITE


    static inline bool Jobs_IsWorkerThread() { return t_workerIndex != 0xFFFFFFFFu; }
    static inline u32  Jobs_WorkerIndex() { return t_workerIndex; }

    // --------------------------
    // Win32 helpers (local to TU)
    // --------------------------
    static u32 Win32_HardwareThreadCount() {
        DWORD c = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        return (c == 0) ? 1u : (u32)c;
    }

    static HANDLE Win32_CreateSemaphore() {
        return CreateSemaphoreW(nullptr, 0, 0x7fffffff, nullptr);
    }

    static void Win32_DestroySemaphore(HANDLE sem) {
        if(sem) CloseHandle(sem);
    }

    static void Win32_PostSemaphore(HANDLE sem, u32 count) {
        if(!sem || count == 0) return;
        ReleaseSemaphore(sem, (LONG)count, nullptr);
    }

    static bool Win32_WaitSemaphore(HANDLE sem, u32 timeoutMs) {
        if(!sem) return false;

        DWORD r = WaitForSingleObject(sem, (DWORD)timeoutMs);

        if(r == WAIT_OBJECT_0) return true;

#if !defined(NDEBUG)
        if(r == WAIT_FAILED) {
            CORE_LOG_ERROR("WaitForSingleObject failed (err=%lu)", (unsigned long)GetLastError());
        }
#endif

        return false; // timeout, abandoned (shouldn't happen for sem), or failed
    }

    // --------------------------
    // Core state (lives in this TU)
    // --------------------------
    struct JobCounter {
        std::atomic<i32> value{ 0 };
    };

    static constexpr u8 kVictimCacheSize = 4;
    static constexpr u8 kVictimScoreBoost = 8;
    static constexpr u8 kVictimScorePenalty = 2;
    static constexpr u8 kVictimScoreMax = 255;
    static constexpr u8 kVictimProbeCount = 4;
    static constexpr u8 kVictimExploreMask = 7;

    struct Worker {
        HANDLE thread = nullptr; // worker0(main) has null
        u32 index = 0;

        ChaseLevDeque deque{};
        Memory::Arena scratchArena{};
        Memory::Allocator scratchAlloc{};   // MakeArenaAllocator(scratchArena)
        bool scratchEnabled = false;


        // victim cache
        u32 victimCache[kVictimCacheSize] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
        u8 victimScore[kVictimCacheSize] = { 0, 0, 0, 0 };
        u32 victimCursor = 0;

        u32 probeCursor = 1;
        u8 missStreak = 0;

        u64 submitFuseSpins = 0;
    };

    struct JobSystemState {
        bool initialized = false;
        Memory::Allocator* alloc = nullptr;
        JobSystemConfig cfg{};

        u32 workerCount = 0;   // includes worker0(main)
        Worker* workers = nullptr;

        std::atomic<bool> stop{ false };
        HANDLE workSem = nullptr;

        MPMCQueue inject{};

        std::atomic<u32> sleepingWorkers{ 0 }; // #workers currently blocked on semaphore (approx)

        Memory::Pool counterPool{};
        Memory::Allocator counterAlloc{};
        Thread::SpinLock counterLock{};

        Memory::Pool payloadPool{};
        Memory::Allocator payloadAlloc{};
        Thread::SpinLock payloadLock{};

        u32 mainThreadId = 0;

        Thread::SpinLock mainLock{};
        Container::Array<Job> mainQueue;
    };

    static JobSystemState g_jobs;
    static std::atomic<u32> g_stealStart{ 0 };

    static inline void Jobs_RunJob(Job& j) {
        CORE_ASSERT(j.fn);

        if(Jobs_IsWorkerThread()) {
            const u32 wi = Jobs_WorkerIndex();
            CORE_ASSERT(wi < g_jobs.workerCount);
            Worker& self = g_jobs.workers[wi];
            if(self.scratchEnabled) {
                ArenaReset(self.scratchArena);
            }
        }

        j.fn(j.user);

        if(j.counter)
            j.counter->value.fetch_sub(1, std::memory_order_acq_rel);
    }

    static bool Jobs_TryPopMain(Job& out) {
        Thread::SpinLockGuard g(g_jobs.mainLock);
        if(g_jobs.mainQueue.empty())
            return false;

        const u64 last = g_jobs.mainQueue.size() - 1;
        out = g_jobs.mainQueue[last];
        g_jobs.mainQueue.pop_back();
        return true;
    }

    static inline void Worker_RecordVictim(Worker& w, u32 victim) {
        const u32 n = g_jobs.workerCount;
        if(victim == 0xFFFFFFFFu) return;
        if(victim >= n) return;
        if(victim == w.index) return;

        // If it's already in cache, boost score instead of churning.
        for(u32 i = 0; i < kVictimCacheSize; ++i) {
            if(w.victimCache[i] == victim) {
                const u32 boosted = (u32)w.victimScore[i] + (u32)kVictimScoreBoost;
                w.victimScore[i] = (u8)((boosted > kVictimScoreMax) ? kVictimScoreMax : boosted);
                return;
            }
        }

        // Otherwise: replace the weakest slot.
        u32 worst = 0;
        u8  worstScore = w.victimScore[0];
        for(u32 i = 1; i < kVictimCacheSize; ++i) {
            if(w.victimScore[i] <= worstScore) {
                worst = i;
                worstScore = w.victimScore[i];
            }
        }

        w.victimCache[worst] = victim;
        w.victimScore[worst] = kVictimScoreBoost;
    }

    static inline void Worker_PenalizeVictimSlot(Worker& w, u32 slot) {
        u8 s = w.victimScore[slot];
        if(s == 0) return;
        w.victimScore[slot] = (s > kVictimScorePenalty) ? (u8)(s - kVictimScorePenalty) : 0;
        if(w.victimScore[slot] == 0) {
            w.victimCache[slot] = 0xFFFFFFFFu; // free the slot
        }
    }

    static inline bool Worker_TryStealFrom(Worker& thief, u32 victim, Job& out) {
        if(victim == thief.index) return false;
        return ChaseLev_StealTop(g_jobs.workers[victim].deque, out);
    }

    static bool Jobs_TryExecuteOne() {
        if(!g_jobs.initialized)
            return false;

        Job j{};

        // Main thread (worker0) must service main-only tasks.
        if(Jobs_IsWorkerThread() && Jobs_WorkerIndex() == 0) {
            if(Jobs_TryPopMain(j)) {
                Jobs_RunJob(j);
                return true;
            }
        }

        if(Jobs_IsWorkerThread()) {
            const u32 wi = Jobs_WorkerIndex();
            CORE_ASSERT(wi < g_jobs.workerCount);
            Worker& self = g_jobs.workers[wi];

            // 1) Local fast path
            if(ChaseLev_PopBottom(self.deque, j)) {
                self.missStreak = 0;
                Jobs_RunJob(j);
                return true;
            }

            // 2) Drain inject early to avoid inject starvation
            if(MPMCQueue_Dequeue(g_jobs.inject, j)) {
                self.missStreak = 0;
                Jobs_RunJob(j);
                return true;
            }

            const u32 me = self.index;
            const u32 n = g_jobs.workerCount;

            if(n <= 1) {
                // nothing to steal from
                self.missStreak = (self.missStreak < 255) ? (u8)(self.missStreak + 1) : 255;
                return false;
            }

            // 3) Cached victims (prefer higher score)
            // Simple: do kVictimCacheSize passes, each time pick best remaining score.
            for(u32 attempt = 0; attempt < kVictimCacheSize; ++attempt) {
                u32 best = 0xFFFFFFFFu;
                u8  bestScore = 0;

                for(u32 i = 0; i < kVictimCacheSize; ++i) {
                    const u32 v = self.victimCache[i];
                    const u8  s = self.victimScore[i];
                    if(v == 0xFFFFFFFFu) continue;
                    if(v >= n || v == me) continue;
                    if(s <= bestScore) continue;
                    bestScore = s;
                    best = i;
                }

                if(best == 0xFFFFFFFFu)
                    break;

                const u32 victim = self.victimCache[best];

                if(ChaseLev_StealTop(g_jobs.workers[victim].deque, j)) {
                    // Success: boost/confirm victim and reset miss streak.
                    Worker_RecordVictim(self, victim);
                    self.missStreak = 0;
                    Jobs_RunJob(j);
                    return true;
                }
                else {
                    // Miss: penalize slot so bad victims fade out.
                    Worker_PenalizeVictimSlot(self, best);
                }
            }

            // 4) Bounded probe (O(1) even when n is huge)
            // Probe a few victims in a ring. This learns new hot victims.
            {
                // Choose a step that isn't 0 and tends to walk the ring.
                // Odd step helps cover power-of-two n well.
                const u32 step = (n > 2) ? ((me * 2u + 1u) | 1u) : 1u;

                u32 cursor = self.probeCursor;
                for(u32 p = 0; p < (u32)kVictimProbeCount; ++p) {
                    cursor = (cursor + step) % n;
                    u32 victim = cursor;
                    if(victim == me) victim = (victim + 1) % n;

                    if(ChaseLev_StealTop(g_jobs.workers[victim].deque, j)) {
                        Worker_RecordVictim(self, victim);
                        self.probeCursor = cursor;
                        self.missStreak = 0;
                        Jobs_RunJob(j);
                        return true;
                    }
                }
                self.probeCursor = cursor;
            }

            // 5) Occasional exploration when we keep missing
            // This is a cheap “break out of a bad local equilibrium” mechanism.
            self.missStreak = (self.missStreak < 255) ? (u8)(self.missStreak + 1) : 255;

            if((self.missStreak & kVictimExploreMask) == 0) {
                const u32 start = g_stealStart.fetch_add(1, std::memory_order_relaxed);
                const u32 victim = (start % n);
                if(victim != me) {
                    if(ChaseLev_StealTop(g_jobs.workers[victim].deque, j)) {
                        Worker_RecordVictim(self, victim);
                        self.missStreak = 0;
                        Jobs_RunJob(j);
                        return true;
                    }
                }
            }
        }

        // External thread: keep your existing behavior
        const u32 n = g_jobs.workerCount;
        if(n > 0) {
            const u32 start = g_stealStart.fetch_add(1, std::memory_order_relaxed);
            for(u32 k = 0; k < n; ++k) {
                const u32 victim = (start + k) % n;
                if(ChaseLev_StealTop(g_jobs.workers[victim].deque, j)) {
                    Jobs_RunJob(j);
                    return true;
                }
            }
        }

        if(MPMCQueue_Dequeue(g_jobs.inject, j)) {
            Jobs_RunJob(j);
            return true;
        }

        return false;
    }

    static unsigned __stdcall Win32_WorkerThreadMain(void* p) {
        Worker* w = (Worker*)p;
        t_workerIndex = w->index;

#if !defined(NDEBUG)
        // Name the thread (visible in VS debugger / Task Manager)
        wchar_t name[32];
        _snwprintf_s(name, _TRUNCATE, L"Worker %u", (unsigned)w->index);
        Thread::ThreadSetName(name);
        Memory::TrackingSetThreadTag(Memory::AllocTag::Jobs);
#endif

        Thread::SpinWait sw;

        for(;;) {
            // 1) Always try to do work first.
            if(Jobs_TryExecuteOne()) {
                sw.Reset();
                continue;
            }

            // 2) No work found. If shutdown requested, exit *only now*.
            if(g_jobs.stop.load(std::memory_order_acquire))
                break;

            // 3) Backoff / sleep
            sw.Pause();

            if(sw.count > 50) {
                // Mark sleeping BEFORE the final check + wait.
                g_jobs.sleepingWorkers.fetch_add(1, std::memory_order_release);

                // One last check to avoid sleeping if work appeared right now.
                if(!g_jobs.stop.load(std::memory_order_acquire) && !Jobs_TryExecuteOne()) {
                    Win32_WaitSemaphore(g_jobs.workSem, kWaitInfinite);
                }

                g_jobs.sleepingWorkers.fetch_sub(1, std::memory_order_release);
                sw.Reset();
            }
        }

        return 0;
    }

    // --------------------------
    // Public API
    // --------------------------
    bool Jobs_IsInitialized() {
        return g_jobs.initialized;
    }

    bool Jobs_IsStopping() {
        if(!g_jobs.initialized)
            return true;
        return g_jobs.stop.load(std::memory_order_acquire);
    }

    bool Jobs_Init(const JobSystemConfig& cfg, Memory::Allocator* alloc) {
        if(g_jobs.initialized)
            return true;

        // explicit reset (no g_jobs = {} due to atomics)
        g_jobs.initialized = false;
        g_jobs.alloc = alloc ? alloc : Memory::GetDefaultAllocator();
        g_jobs.cfg = cfg;
        g_jobs.workerCount = 0;
        g_jobs.workers = nullptr;
        g_jobs.stop.store(false, std::memory_order_relaxed);
        g_jobs.workSem = nullptr;
        g_jobs.sleepingWorkers.store(0, std::memory_order_relaxed);

        CORE_ASSERT(g_jobs.alloc);

		// ---- Counter pool ----
        {
            const bool ok = PoolInit(g_jobs.counterPool, g_jobs.alloc, sizeof(JobCounter), g_jobs.cfg.counterPoolCapacity, alignof(JobCounter));
            CORE_ASSERT(ok && "Counter pool init failed");
            g_jobs.counterAlloc = MakePoolAllocator(g_jobs.counterPool);
            g_jobs.counterAlloc.name = "JobsCounterPool";
        }
		// ---- Payload pool ----
        {
            const u64 bs = (g_jobs.cfg.payloadPoolBlockSize == 0) ? 128 : g_jobs.cfg.payloadPoolBlockSize;
            const u64 bc = (g_jobs.cfg.payloadPoolBlockCount == 0) ? 131072 : g_jobs.cfg.payloadPoolBlockCount;

            const bool ok = PoolInit(g_jobs.payloadPool, g_jobs.alloc, bs, bc, 16); // nice default; pool will clamp to >= alignof(void*)

            CORE_ASSERT(ok && "Payload pool init failed");
            g_jobs.payloadAlloc = MakePoolAllocator(g_jobs.payloadPool);
            g_jobs.payloadAlloc.name = "JobsPayloadPool";
        }


        if(!MPMCQueue_Init(g_jobs.inject, g_jobs.alloc, g_jobs.cfg.injectQueueCapacity)) {
            PoolShutdown(g_jobs.payloadPool);
            g_jobs.payloadAlloc = {};
            PoolShutdown(g_jobs.counterPool);
            g_jobs.counterAlloc = {};
            return false;
        }

        g_jobs.workSem = Win32_CreateSemaphore();
        if(!g_jobs.workSem) {
            MPMCQueue_Shutdown(g_jobs.inject);

            PoolShutdown(g_jobs.payloadPool);
            g_jobs.payloadAlloc = {};

            PoolShutdown(g_jobs.counterPool);
            g_jobs.counterAlloc = {};

            return false;
        }

        u32 hw = Win32_HardwareThreadCount();

        u32 desired = cfg.workerCount;
        if(desired == 0)
            desired = hw;
        if(desired < 1)
            desired = 1;

        g_jobs.workerCount = desired;

        g_jobs.workers = AllocT<Worker>(g_jobs.alloc, g_jobs.workerCount);
        CORE_ASSERT(g_jobs.workers);

        // IMPORTANT: placement-new each Worker so atomics + deque are initialized
        for(u32 i = 0; i < g_jobs.workerCount; ++i) {
            new (&g_jobs.workers[i]) Worker(); // value-init members
            g_jobs.workers[i].index = i;
            g_jobs.workers[i].thread = nullptr;

            for(u32 k = 0; k < kVictimCacheSize; ++k) {
                g_jobs.workers[i].victimCache[k] = 0xFFFFFFFFu;
                g_jobs.workers[i].victimScore[k] = 0;
            }
            g_jobs.workers[i].victimCursor = 0;
            g_jobs.workers[i].probeCursor = 1;
            g_jobs.workers[i].missStreak = 0;
            g_jobs.workers[i].missStreak = 0;
            g_jobs.mainThreadId = Thread::ThreadId();

            g_jobs.mainQueue.setAllocator(g_jobs.alloc);
            g_jobs.mainQueue.reserve(256); // tune any time

            // Init deque BEFORE any thread can run
            const bool ok = ChaseLev_Init(g_jobs.workers[i].deque, g_jobs.alloc, g_jobs.cfg.workerDequeCapacity);
            if(!ok) {
                // rollback the deques we already initialized and free workers
                for(u32 j = 0; j < i; ++j) {
                    if(g_jobs.workers[j].scratchEnabled) {
                        ArenaShutdown(g_jobs.workers[j].scratchArena);
                        g_jobs.workers[j].scratchArena = {};
                        g_jobs.workers[j].scratchAlloc = {};
                        g_jobs.workers[j].scratchEnabled = false;
                    }

                    ChaseLev_Shutdown(g_jobs.workers[j].deque);
                    g_jobs.workers[j].~Worker();
                }
                FreeT(g_jobs.alloc, g_jobs.workers, g_jobs.workerCount);
                g_jobs.workers = nullptr;
                g_jobs.workerCount = 0;

                Win32_DestroySemaphore(g_jobs.workSem);
                g_jobs.workSem = nullptr;

                MPMCQueue_Shutdown(g_jobs.inject);

                PoolShutdown(g_jobs.payloadPool);
                g_jobs.payloadAlloc = {};
                PoolShutdown(g_jobs.counterPool);
                g_jobs.counterAlloc = {};

                return false;
            }
            CORE_ASSERT(ok);

            // --- NEW: per-worker scratch arena (optional) ---
            if(g_jobs.cfg.workerScratchBytes > 0) {
                const bool okS = ArenaInit(g_jobs.workers[i].scratchArena, g_jobs.alloc, g_jobs.cfg.workerScratchBytes);

                if(!okS) {
                    // rollback this worker + previous ones
                    for(u32 j = 0; j <= i; ++j) {
                        if(g_jobs.workers[j].scratchEnabled) {
                            ArenaShutdown(g_jobs.workers[j].scratchArena);
                            g_jobs.workers[j].scratchArena = {};
                            g_jobs.workers[j].scratchAlloc = {};
                            g_jobs.workers[j].scratchEnabled = false;
                        }
                        ChaseLev_Shutdown(g_jobs.workers[j].deque);
                        g_jobs.workers[j].~Worker();
                    }

                    FreeT(g_jobs.alloc, g_jobs.workers, g_jobs.workerCount);
                    g_jobs.workers = nullptr;
                    g_jobs.workerCount = 0;

                    Win32_DestroySemaphore(g_jobs.workSem);
                    g_jobs.workSem = nullptr;

                    MPMCQueue_Shutdown(g_jobs.inject);

                    PoolShutdown(g_jobs.payloadPool);
                    g_jobs.payloadAlloc = {};
                    PoolShutdown(g_jobs.counterPool);
                    g_jobs.counterAlloc = {};

                    return false;
                }

                g_jobs.workers[i].scratchAlloc = MakeArenaAllocator(g_jobs.workers[i].scratchArena);
                g_jobs.workers[i].scratchAlloc.name = "JobsWorkerScratch";
                g_jobs.workers[i].scratchEnabled = true;
            }
        }

        // Main thread = worker0
        t_workerIndex = 0;
        Thread::ThreadSetName(L"Worker 0 (Main)");

        // Spawn threads 1..N-1 AFTER deques exist
        for(u32 i = 1; i < g_jobs.workerCount; ++i) {
            unsigned tid = 0;
            g_jobs.workers[i].thread = (HANDLE)_beginthreadex(nullptr, 0, &Win32_WorkerThreadMain, &g_jobs.workers[i], 0, &tid);

            CORE_ASSERT(g_jobs.workers[i].thread && "Failed to create worker thread");
        }

        g_jobs.initialized = true;

        CORE_LOG_INFO("Jobs_Init: workers=%u (main=0) injectCap=%u", (unsigned)g_jobs.workerCount, (unsigned)g_jobs.inject.capacity);

        return true;
    }

    void Jobs_Shutdown() {
        if(!g_jobs.initialized)
            return;

        CORE_ASSERT(g_jobs.alloc);

        g_jobs.stop.store(true, std::memory_order_release);

        // Wake everyone so they can exit
        Win32_PostSemaphore(g_jobs.workSem, g_jobs.workerCount);

        // Main thread helps drain remaining work too.
        for(;;) {
            const bool did = Jobs_TryExecuteOne();
            (void)Jobs_PumpMain(0);
            if(!did)
                break;
        }

        // Join threads 1..N-1
        for(u32 i = 1; i < g_jobs.workerCount; ++i) {
            HANDLE h = g_jobs.workers[i].thread;
            if(h) {
                WaitForSingleObject(h, INFINITE);
                CloseHandle(h);
                g_jobs.workers[i].thread = nullptr;
            }
        }

        // Safety: if anything slipped in late, drain once more.
        for(;;) {
            const bool did = Jobs_TryExecuteOne();
            (void)Jobs_PumpMain(0);
            if(!did) break;
        }

        Win32_DestroySemaphore(g_jobs.workSem);
        g_jobs.workSem = nullptr;

        // Clear TLS for main
        t_workerIndex = 0xFFFFFFFFu;

        if(g_jobs.workers) {
            for(u32 i = 0; i < g_jobs.workerCount; ++i) {

                if(g_jobs.workers[i].scratchEnabled) {
                    ArenaShutdown(g_jobs.workers[i].scratchArena);
                    g_jobs.workers[i].scratchArena = {};
                    g_jobs.workers[i].scratchAlloc = {};
                    g_jobs.workers[i].scratchEnabled = false;
                }

                ChaseLev_Shutdown(g_jobs.workers[i].deque);
                g_jobs.workers[i].~Worker();
            }

            FreeT(g_jobs.alloc, g_jobs.workers, g_jobs.workerCount);
            g_jobs.workers = nullptr;
        }
        g_jobs.workerCount = 0;

        (void)Jobs_PumpMain(0);
        g_jobs.mainQueue.release();

        MPMCQueue_Shutdown(g_jobs.inject);

        PoolShutdown(g_jobs.payloadPool);
        g_jobs.payloadAlloc = {};

        PoolShutdown(g_jobs.counterPool);
        g_jobs.counterAlloc = {};

        g_jobs.initialized = false;
        g_jobs.alloc = nullptr;
        g_jobs.cfg = {};
        g_jobs.stop.store(false, std::memory_order_relaxed);

        CORE_LOG_INFO("Jobs_Shutdown");
    }

    void Jobs_PostToMain(JobFunc func, void* user) {
        Jobs_PostToMain(func, user, nullptr);
    }

    void Jobs_PostToMain(JobFunc func, void* user, JobCounter* counter) {
        CORE_ASSERT(g_jobs.initialized);
        CORE_ASSERT(func);

        // Mirror normal submit semantics: counter tracks this task too.
        if(counter)
            counter->value.fetch_add(1, std::memory_order_acq_rel);

        Job j{};
        j.fn = func;
        j.user = user;
        j.counter = counter;

        {
            Thread::SpinLockGuard g(g_jobs.mainLock);
            g_jobs.mainQueue.push_back(j);
        }

        // No semaphore wake needed:
        // - main thread will pump / execute (worker0)
        // - if main is waiting, Jobs_TryExecuteOne() will pick it up
    }

    u32 Jobs_PumpMain(u32 maxTasks) {
        CORE_ASSERT(g_jobs.initialized);

#if !defined(NDEBUG)
        CORE_ASSERT(Thread::ThreadId() == g_jobs.mainThreadId && "Jobs_PumpMain must be called from the main thread");
#endif

        u32 ran = 0;

        for(;;) {
            if(maxTasks != 0 && ran >= maxTasks)
                break;

            Job j{};
            if(!Jobs_TryPopMain(j))
                break;

            Jobs_RunJob(j);
            ++ran;
        }

        return ran;
    }

    JobCounter* Jobs_CounterCreate(i32 initial) {
        CORE_ASSERT(g_jobs.initialized);

        JobCounter* c = nullptr;
        {
            Thread::SpinLockGuard g(g_jobs.counterLock);
            c = (JobCounter*)Alloc(&g_jobs.counterAlloc, sizeof(JobCounter), alignof(JobCounter));
        }
        if(!c) return nullptr;

        new (c) JobCounter();
        c->value.store(initial, std::memory_order_relaxed);
        return c;
    }

    void Jobs_CounterAdd(JobCounter* c, i32 delta) {
        if(!c) return;
        c->value.fetch_add(delta, std::memory_order_acq_rel);
    }

    void Jobs_CounterRelease(JobCounter* c) {
        if(!c) return;
        c->~JobCounter();
        {
            Thread::SpinLockGuard g(g_jobs.counterLock);
            Free(&g_jobs.counterAlloc, c, sizeof(JobCounter), alignof(JobCounter));
        }
    }

    // Submission
    static inline void Jobs_WakeOneIfSleeping() {
        if(g_jobs.sleepingWorkers.load(std::memory_order_acquire) > 0) {
            Win32_PostSemaphore(g_jobs.workSem, 1);
        }
    }

    static inline void Jobs_RunInlineFallback_WorkerOnly(const Job& j) {
        CORE_ASSERT(j.fn);

        // We're on a worker thread here by construction.
        // This preserves "counter++ in submit" => "counter-- after running".
        j.fn(j.user);

        if(j.counter)
            j.counter->value.fetch_sub(1, std::memory_order_acq_rel);
    }

    static constexpr u64 kSubmitWedgeFuseSpins = 200'000'000ULL; // tune

    void Jobs_Submit(JobFunc func, void* user) {
        Jobs_Submit(func, user, nullptr);
    }

    void Jobs_Submit(JobFunc func, void* user, JobCounter* counter) {
        CORE_ASSERT(g_jobs.initialized);
        CORE_ASSERT(func);

        if(g_jobs.stop.load(std::memory_order_acquire)) {
#if !defined(NDEBUG)
            CORE_ASSERT(false && "Jobs_Submit called after shutdown started");
#endif
            if(counter)
                counter->value.fetch_add(1, std::memory_order_acq_rel);

            func(user);

            if(counter)
                counter->value.fetch_sub(1, std::memory_order_acq_rel);

            return;
        }

        if(counter)
            counter->value.fetch_add(1, std::memory_order_acq_rel);

        Job j{};
        j.fn = func;
        j.user = user;
        j.counter = counter;

        // -------------------------
        // Worker thread submission
        // -------------------------
        if(Jobs_IsWorkerThread()) {
            Worker& self = g_jobs.workers[Jobs_WorkerIndex()];

            // Empty -> non-empty transition check (wake-up optimization)
            const u32 b = self.deque.bottom.load(std::memory_order_relaxed);
            const u32 t = self.deque.top.load(std::memory_order_acquire);
            const bool wasEmpty = (b == t);

            // 1) Prefer local push
            if(ChaseLev_PushBottom(self.deque, j)) {
                self.submitFuseSpins = 0; // forward progress
                if(wasEmpty)
                    Jobs_WakeOneIfSleeping();
                return;
            }

            // 2) Local deque full -> spill loop with backpressure
#if !defined(NDEBUG)
            u64 warnSpins = 0;
#endif
            for(;;) {
                // 2a) Try inject (global visibility)
                if(MPMCQueue_Enqueue(g_jobs.inject, j)) {
                    self.submitFuseSpins = 0; // forward progress
                    Jobs_WakeOneIfSleeping();
                    return;
                }

                // 2b) If inject is full, try local again (maybe we freed space)
                if(ChaseLev_PushBottom(self.deque, j)) {
                    self.submitFuseSpins = 0; // forward progress
                    return;
                }

                // 2c) Backpressure: do useful work (drain inject / steal / run)
                if(Jobs_TryExecuteOne()) {
                    self.submitFuseSpins = 0; // we did work; system is moving
#if !defined(NDEBUG)
                    warnSpins = 0;
#endif
                    continue;
                }

                // 2d) No work to execute and still can't enqueue => this is “stuck”.
                Thread::CpuRelax();

#if !defined(NDEBUG)
                if(++warnSpins == 50'000'000ULL) {
                    CORE_LOG_WARN("Jobs_Submit(worker): inject full; backpressure active (draining/yielding)");
                    warnSpins = 0;
                }
#endif

                // 2e) Never-ever wedge fuse (worker-only):
                // Only increments in the truly stuck case.
                if(++self.submitFuseSpins >= kSubmitWedgeFuseSpins) {
                    self.submitFuseSpins = 0;
                    Jobs_RunInlineFallback_WorkerOnly(j);
                    return;
                }
            }
        }

        // -------------------------
        // External thread submission
        // -------------------------
#if !defined(NDEBUG)
        u64 warnSpins = 0;
#endif
        for(;;) {
            if(MPMCQueue_Enqueue(g_jobs.inject, j)) {
                Jobs_WakeOneIfSleeping();
                return;
            }

            // Backpressure: external threads can still help drain/steal.
            if(Jobs_TryExecuteOne()) {
#if !defined(NDEBUG)
                warnSpins = 0;
#endif
                continue;
            }

            Thread::CpuRelax();

#if !defined(NDEBUG)
            if(++warnSpins == 50'000'000ULL) {
                CORE_LOG_WARN("Jobs_Submit(external): inject full; backpressure active (steal/drain/yield)");
                warnSpins = 0;
            }
#endif
        }
    }

    void Jobs_Wait(JobCounter* c) {
        if(!c)
            return;

        Thread::SpinWait sw;

#if !defined(NDEBUG)
        u64 spins = 0;
#endif
        while(c->value.load(std::memory_order_acquire) > 0) {
            if(Jobs_TryExecuteOne()) {
                sw.Reset();
                continue;
            }
            sw.Pause();
#if !defined(NDEBUG)
            if(++spins == 50000000ULL) { // adjust
                CORE_LOG_WARN("Jobs_Wait still waiting: counter=%d", c->value.load(std::memory_order_relaxed));
                spins = 0;
            }
#endif

        }
    }

    void Jobs_WaitAndRelease(JobCounter* c) {
        Jobs_Wait(c);
        Jobs_CounterRelease(c);
    }

    void* Jobs_PayloadAlloc(u64 size, u64 align) {
        CORE_ASSERT(g_jobs.initialized);

#if !defined(NDEBUG)
        const u64 maxBlock = g_jobs.payloadPool.blockSize; // confirm field name
        CORE_ASSERT(size <= maxBlock && "Jobs_PayloadAlloc size exceeds payload pool block size");
#endif

        void* p = nullptr;
        {
            Thread::SpinLockGuard g(g_jobs.payloadLock);
            p = Alloc(&g_jobs.payloadAlloc, size, align);
        }

#if !defined(NDEBUG)
        CORE_ASSERT(p && "Jobs_PayloadAlloc failed (pool exhausted?)");
#endif

        return p;
    }

    void Jobs_PayloadFree(void* p, u64 size, u64 align) {
        if(!p) return;
        CORE_ASSERT(g_jobs.initialized);
        {
            Thread::SpinLockGuard g(g_jobs.payloadLock);
            Free(&g_jobs.payloadAlloc, p, size, align);
        }
    }

    JobCounter* Jobs_ParallelFor(u32 begin, u32 end, u32 grainSize, ParallelForFunc func, void* user) {
        CORE_ASSERT(func);
        CORE_ASSERT(grainSize > 0);
        CORE_ASSERT(g_jobs.initialized);

        if(end <= begin)
            return Jobs_CounterCreate(0);

        const u32 count = end - begin;
        const u32 chunks = (count + grainSize - 1) / grainSize;

        JobCounter* c = Jobs_CounterCreate(0);
        if(!c)
            return nullptr;

        struct PFJob {
            u32 start;
            u32 end;
            ParallelForFunc fn;
            void* user;
        };

        for(u32 chunk = 0; chunk < chunks; ++chunk) {
            const u32 s = begin + chunk * grainSize;
            const u32 e = (s + grainSize < end) ? (s + grainSize) : end;

            PFJob* payload = nullptr;
            {
                Thread::SpinLockGuard g(g_jobs.payloadLock);
                payload = (PFJob*)Alloc(&g_jobs.payloadAlloc, sizeof(PFJob), alignof(PFJob));
            }
            CORE_ASSERT(payload && "Jobs payload pool exhausted (increase payloadPoolBlockCount)");

            payload->start = s;
            payload->end = e;
            payload->fn = func;
            payload->user = user;

            auto thunk = [](void* p) {
                PFJob* job = (PFJob*)p;

                for(u32 i = job->start; i < job->end; ++i)
                    job->fn(i, job->user);

                // Return payload to pool
                {
                    Thread::SpinLockGuard g(g_jobs.payloadLock);
                    Free(&g_jobs.payloadAlloc, job, sizeof(PFJob), alignof(PFJob));
                }
            };

            Jobs_Submit(thunk, payload, c);
        }

        return c;
    }

    Memory::Allocator* Jobs_GetScratchAllocator() {
        if(!Jobs_IsWorkerThread())
            return nullptr;

        Worker& self = g_jobs.workers[Jobs_WorkerIndex()];
        if(!self.scratchEnabled)
            return nullptr;

        return &self.scratchAlloc;
    }

}