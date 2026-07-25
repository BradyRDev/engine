#include <engine_core/log.h>
#include <engine_core/math.h>
#include <engine_platform/input.h>
#include <engine_runtime/runtime.h>
#include <engine_runtime/entry.h>
#include <engine_render/render.h>
#include <engine_render/render_handles.h>


#include <atomic>
#include <thread>
#include <engine_job_system/jobs.h>
#include <engine_core/thread_util.h>

#include <engine_asset/asset_manager.h>

#include <windows.h>
#include <Xinput.h>

// ----------------- Stress Test Functions ---------------------------

static void Test_Jobs_SubmitWait_Burst() {
    ENGINE_LOG_INFO("Test_Jobs_SubmitWait_Burst...");

    constexpr ENGINE::u32 N = 500000;

    std::atomic<ENGINE::u32> done{ 0 };

    auto fn = [](void* p) {
        auto* d = (std::atomic<ENGINE::u32>*)p;
        d->fetch_add(1, std::memory_order_relaxed);
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    for(ENGINE::u32 i = 0; i < N; ++i) {
        ENGINE::Jobs_Submit(fn, &done, c);
    }

    ENGINE::Jobs_WaitAndRelease(c);

    ENGINE_ASSERT(done.load(std::memory_order_relaxed) == N);
    ENGINE_LOG_INFO("  ok (N=%u)", (unsigned)N);
}

static void Test_Jobs_StealStorm_TinyJobs() {
    ENGINE_LOG_INFO("Test_Jobs_StealStorm_TinyJobs...");

    constexpr ENGINE::u32 N = 2000000;

    std::atomic<ENGINE::u64> sum{ 0 };

    auto fn = [](void* p) {
        auto* s = (std::atomic<ENGINE::u64>*)p;
        s->fetch_add(1, std::memory_order_relaxed);
        // keep job tiny but not empty
        ENGINE::CpuRelax();
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    for(ENGINE::u32 i = 0; i < N; ++i) {
        ENGINE::Jobs_Submit(fn, &sum, c);
    }

    Jobs_WaitAndRelease(c);

    ENGINE_ASSERT(sum.load(std::memory_order_relaxed) == N);
    ENGINE_LOG_INFO("  ok (N=%u)", (unsigned)N);
}

static void Test_Jobs_ExternalProducers_AndWaiters() {
    ENGINE_LOG_INFO("Test_Jobs_ExternalProducers_AndWaiters...");

    constexpr ENGINE::u32 producerThreads = 6;
    constexpr ENGINE::u32 perThread = 200000;
    constexpr ENGINE::u32 total = producerThreads * perThread;

    std::atomic<ENGINE::u32> done{ 0 };

    auto fn = [](void* p) {
        auto* d = (std::atomic<ENGINE::u32>*)p;
        d->fetch_add(1, std::memory_order_relaxed);
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    std::thread threads[producerThreads];

    for(ENGINE::u32 t = 0; t < producerThreads; ++t) {
        threads[t] = std::thread([&]() {
            for(ENGINE::u32 i = 0; i < perThread; ++i) {
                ENGINE::Jobs_Submit(fn, &done, c);
            }
            // external waiter should "help while waiting" (steal path)
            ENGINE::Jobs_Wait(c);
        });
    }

    for(auto& th : threads) th.join();

    Jobs_WaitAndRelease(c);

    ENGINE_ASSERT(done.load(std::memory_order_relaxed) == total);
    ENGINE_LOG_INFO("  ok (threads=%u total=%u)", (unsigned)producerThreads, (unsigned)total);
}

static void Test_Jobs_ParallelFor_Sum() {
    ENGINE_LOG_INFO("Test_Jobs_ParallelFor_Sum...");

    constexpr ENGINE::u32 N = 5000000;
    constexpr ENGINE::u32 grain = 256;

    std::atomic<ENGINE::u64> sum{ 0 };

    auto body = [](ENGINE::u32 i, void* user) {
        auto* s = (std::atomic<ENGINE::u64>*)user;
        // deterministic, no overflow risk
        s->fetch_add((ENGINE::u64)(i + 1), std::memory_order_relaxed);
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_ParallelFor(0, N, grain, body, &sum);
    ENGINE_ASSERT(c);

    Jobs_WaitAndRelease(c);

    // expected sum of 1..N = N*(N+1)/2
    const ENGINE::u64 expected = (ENGINE::u64)N * (ENGINE::u64)(N + 1) / 2ull;
    const ENGINE::u64 got = sum.load(std::memory_order_relaxed);
    ENGINE_ASSERT(got == expected);

    ENGINE_LOG_INFO("  ok (N=%u grain=%u)", (unsigned)N, (unsigned)grain);
}

/////////////////////////////////////////////////////////////////////

static void Test_Jobs_NestedParallelFor_Pyramid() {
    ENGINE_LOG_INFO("Test_Jobs_NestedParallelFor_Pyramid...");

    constexpr ENGINE::u32 OuterN = 2000;
    constexpr ENGINE::u32 InnerN = 2000;
    constexpr ENGINE::u32 OuterGrain = 32;
    constexpr ENGINE::u32 InnerGrain = 32;

    std::atomic<ENGINE::u64> total{ 0 };

    struct Ctx {
        std::atomic<ENGINE::u64>* total;
    } ctx{ &total };

    auto outerFn = [](ENGINE::u32 i, void* user) {
        auto* c = (Ctx*)user;

        // Each outer iteration spawns an inner parallel-for and waits for it.
        std::atomic<ENGINE::u64> local{ 0 };

        auto innerFn = [](ENGINE::u32 j, void* u) {
            auto* l = (std::atomic<ENGINE::u64>*)u;
            // small but real work
            l->fetch_add((ENGINE::u64)(j + 1), std::memory_order_relaxed);
            ENGINE::CpuRelax();
        };

        ENGINE::JobCounter* inner = ENGINE::Jobs_ParallelFor(0, InnerN, InnerGrain, innerFn, &local);
        ENGINE_ASSERT(inner);
        ENGINE::Jobs_Wait(inner);
        ENGINE::Jobs_CounterRelease(inner);

        // Mix local into global
        c->total->fetch_add(local.load(std::memory_order_relaxed) ^ (ENGINE::u64)i, std::memory_order_relaxed);
    };

    ENGINE::JobCounter* outer = ENGINE::Jobs_ParallelFor(0, OuterN, OuterGrain, outerFn, &ctx);
    ENGINE_ASSERT(outer);

    Jobs_WaitAndRelease(outer);

    ENGINE_LOG_INFO("  ok (Outer=%u Inner=%u total=%llu)",
        (unsigned)OuterN, (unsigned)InnerN, (unsigned long long)total.load(std::memory_order_relaxed));
}

static void Test_Jobs_SharedCounter_ProducersWaiters() {
    ENGINE_LOG_INFO("Test_Jobs_SharedCounter_ProducersWaiters...");

    constexpr ENGINE::u32 Producers = 8;
    constexpr ENGINE::u32 Waiters = 8;
    constexpr ENGINE::u32 PerProd = 300000;
    constexpr ENGINE::u32 Total = Producers * PerProd;

    std::atomic<ENGINE::u32> done{ 0 };

    auto fn = [](void* p) {
        auto* d = (std::atomic<ENGINE::u32>*)p;
        d->fetch_add(1, std::memory_order_relaxed);
        // tiny noise
        ENGINE::CpuRelax();
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    std::thread prod[Producers];
    std::thread wait[Waiters];

    // Producers submit a lot.
    for(ENGINE::u32 t = 0; t < Producers; ++t) {
        prod[t] = std::thread([&]() {
            for(ENGINE::u32 i = 0; i < PerProd; ++i)
                ENGINE::Jobs_Submit(fn, &done, c);
        });
    }

    // Waiters repeatedly wait while producers still running.
    for(ENGINE::u32 t = 0; t < Waiters; ++t) {
        wait[t] = std::thread([&]() {
            // Repeated waits stress “wait helps execute” and steal paths.
            for(int k = 0; k < 20; ++k) {
                ENGINE::Jobs_Wait(c);
                // tiny pause
                std::this_thread::yield();
            }
        });
    }

    for(auto& th : prod) th.join();
    for(auto& th : wait) th.join();

    Jobs_WaitAndRelease(c);

    ENGINE_ASSERT(done.load(std::memory_order_relaxed) == Total);
    ENGINE_LOG_INFO("  ok (done=%u)", (unsigned)done.load(std::memory_order_relaxed));
}

static void Test_Jobs_DequePressure_SpillAndSteal() {
    ENGINE_LOG_INFO("Test_Jobs_DequePressure_SpillAndSteal...");

    constexpr ENGINE::u32 N = 3000000;

    std::atomic<ENGINE::u64> sum{ 0 };

    auto tiny = [](void* p) {
        auto* s = (std::atomic<ENGINE::u64>*)p;
        s->fetch_add(1, std::memory_order_relaxed);

        // Encourage interleavings
        ENGINE::CpuRelax();
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    // Burst submit from main (worker0) to pressure its deque hard.
    for(ENGINE::u32 i = 0; i < N; ++i) {
        ENGINE::Jobs_Submit(tiny, &sum, c);
    }

    Jobs_WaitAndRelease(c);

    ENGINE_ASSERT(sum.load(std::memory_order_relaxed) == N);
    ENGINE_LOG_INFO("  ok (N=%u)", (unsigned)N);
}

struct RecNode {
    int depth;
    int fanout;
    std::atomic<ENGINE::u32>* visited;
    ENGINE::JobCounter* counter;
    ENGINE::Allocator* alloc;
};

static void RecursiveFanOutFn(void* p) {
    RecNode* n = (RecNode*)p;

    n->visited->fetch_add(1, std::memory_order_relaxed);

    if(n->depth > 0) {
        for(int i = 0; i < n->fanout; ++i) {
            RecNode* child = ENGINE::AllocT<RecNode>(n->alloc);
            ENGINE_ASSERT(child);

            child->depth = n->depth - 1;
            child->fanout = n->fanout;
            child->visited = n->visited;
            child->counter = n->counter;
            child->alloc = n->alloc;

            ENGINE::Jobs_Submit(&RecursiveFanOutFn, child, n->counter);
        }
    }

    ENGINE::FreeT(n->alloc, n);
}

static void Test_Jobs_RecursiveFanOut() {
    ENGINE_LOG_INFO("Test_Jobs_RecursiveFanOut...");

    constexpr int Depth = 7;  // start smaller for safety
    constexpr int Fan = 5;

    // total nodes = sum(Fan^k, k=0..Depth)
    ENGINE::u32 expected = 0;
    ENGINE::u32 pow = 1;
    for(int i = 0; i <= Depth; ++i) {
        expected += pow;
        pow *= Fan;
    }

    std::atomic<ENGINE::u32> visited{ 0 };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    ENGINE::Allocator* a = ENGINE::GetDefaultAllocator();

    RecNode* root = ENGINE::AllocT<RecNode>(a);
    ENGINE_ASSERT(root);

    root->depth = Depth;
    root->fanout = Fan;
    root->visited = &visited;
    root->counter = c;
    root->alloc = a;

    ENGINE::Jobs_Submit(&RecursiveFanOutFn, root, c);

    ENGINE::Jobs_Wait(c);
    ENGINE::Jobs_CounterRelease(c);

    ENGINE_ASSERT(visited.load(std::memory_order_relaxed) == expected);

    ENGINE_LOG_INFO("  ok (visited=%u)", (unsigned)visited.load(std::memory_order_relaxed));
}

static void Test_Jobs_ShutdownRace_SubmitSpam(ENGINE::Runtime* rt) {
    ENGINE_LOG_INFO("Test_Jobs_ShutdownRace_SubmitSpam...");

    std::atomic<bool> stop{ false };
    std::atomic<ENGINE::u64> ran{ 0 };

    auto fn = [](void* p) {
        auto* r = (std::atomic<ENGINE::u64>*)p;
        r->fetch_add(1, std::memory_order_relaxed);
    };

    std::thread spammer([&]() {
        while(!stop.load(std::memory_order_relaxed)) {
            ENGINE::Jobs_Submit(fn, &ran);
        }
    });

    // Let it spam briefly
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // Tell runtime to quit (this will eventually trigger Jobs_Shutdown via shutdown stack)
    rt->requestQuit(0);

    stop.store(true, std::memory_order_relaxed);
    spammer.join();

    ENGINE_LOG_INFO("  ok (ran=%llu)", (unsigned long long)ran.load(std::memory_order_relaxed));
}

/////////////////////////////////////////////////////////////////////

static void Test_Jobs_WorkerScratch_ResetPerJob() {
    ENGINE_LOG_INFO("Test_Jobs_WorkerScratch_ResetPerJob...");

    // We want enough jobs that each worker runs many jobs.
    // If scratch isn't reset, eventually allocations fail.
    constexpr ENGINE::u32 JobsPerWorker = 2000;

    // Allocate "big" from scratch each job.
    // Tune this based on cfg.workerScratchBytes.
    constexpr ENGINE::u64 Big = 128 * 1024; // 128 KB

    std::atomic<ENGINE::u32> ok{ 0 };

    auto fn = [](void* p) {
        auto* ok = (std::atomic<ENGINE::u32>*)p;

        ENGINE::Allocator* a = ENGINE::Jobs_GetScratchAllocator();
        ENGINE_ASSERT(a && "Jobs_GetScratchAllocator() returned null inside worker job");

        // Hit the arena hard.
        void* mem = ENGINE::Alloc(a, Big, 16);
        ENGINE_ASSERT(mem && "Scratch alloc failed (likely not resetting per job or scratch too small)");

        // Touch memory to ensure it's really mapped/usable.
        std::memset(mem, 0xCD, (size_t)Big);

        ok->fetch_add(1, std::memory_order_relaxed);
    };

    const ENGINE::u32 workers = 32; // you can query g_jobs.workerCount if exposed; otherwise just oversubmit
    const ENGINE::u32 N = workers * JobsPerWorker;

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    for(ENGINE::u32 i = 0; i < N; ++i)
        ENGINE::Jobs_Submit(fn, &ok, c);

    ENGINE::Jobs_Wait(c);
    ENGINE::Jobs_CounterRelease(c);

    ENGINE_ASSERT(ok.load(std::memory_order_relaxed) == N);
    ENGINE_LOG_INFO("  ok (jobs=%u big=%llu)", (unsigned)N, (unsigned long long)Big);
}

static void Test_Jobs_WorkerScratch_AlignmentAndMix() {
    ENGINE_LOG_INFO("Test_Jobs_WorkerScratch_AlignmentAndMix...");

    constexpr ENGINE::u32 N = 500000;

    std::atomic<ENGINE::u32> ok{ 0 };

    struct Params {
        std::atomic<ENGINE::u32>* ok;
    } params{ &ok };

    auto fn = [](void* p) {
        auto* params = (Params*)p;

        ENGINE::Allocator* a = ENGINE::Jobs_GetScratchAllocator();
        ENGINE_ASSERT(a);

        // A little “allocator torture”
        static const ENGINE::u64 sizes[] = { 8, 24, 64, 256, 1024, 4096, 16384 };
        static const ENGINE::u64 aligns[] = { 8, 16, 32, 64 };

        // Deterministic-ish pattern per job (no TLS needed)
        uintptr_t seed = (uintptr_t)p;
        ENGINE::u64 s0 = sizes[(seed >> 4) % (sizeof(sizes) / sizeof(sizes[0]))];
        ENGINE::u64 a0 = aligns[(seed >> 7) % (sizeof(aligns) / sizeof(aligns[0]))];

        void* m0 = ENGINE::Alloc(a, s0, a0);
        ENGINE_ASSERT(m0);

        // Validate alignment
        ENGINE_ASSERT(((uintptr_t)m0 & (a0 - 1)) == 0);

        std::memset(m0, 0xAB, (size_t)s0);

        // A couple more random-ish allocs
        void* m1 = ENGINE::Alloc(a, 512, 16);   ENGINE_ASSERT(m1);
        void* m2 = ENGINE::Alloc(a, 2048, 64);  ENGINE_ASSERT(m2);
        void* m3 = ENGINE::Alloc(a, 128, 8);    ENGINE_ASSERT(m3);

        std::memset(m1, 1, 512);
        std::memset(m2, 2, 2048);
        std::memset(m3, 3, 128);

        params->ok->fetch_add(1, std::memory_order_relaxed);
    };

    ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(c);

    for(ENGINE::u32 i = 0; i < N; ++i)
        ENGINE::Jobs_Submit(fn, &params, c);

    ENGINE::Jobs_Wait(c);
    ENGINE::Jobs_CounterRelease(c);

    ENGINE_ASSERT(ok.load(std::memory_order_relaxed) == N);
    ENGINE_LOG_INFO("  ok (N=%u)", (unsigned)N);
}

// --- helpers for the test (file-local / static) ---
static void Test_Scratch_InnerPF(ENGINE::u32 i, void* user) {
    (void)i;
    auto* total = (std::atomic<ENGINE::u64>*)user;

    ENGINE::Allocator* a = ENGINE::Jobs_GetScratchAllocator();
    ENGINE_ASSERT(a);

    void* mem = ENGINE::Alloc(a, 4096, 16);
    ENGINE_ASSERT(mem);
    std::memset(mem, 0x5A, 4096);

    total->fetch_add(1, std::memory_order_relaxed);
}

static void Test_Scratch_OuterJob(void* user) {
    auto* total = (std::atomic<ENGINE::u64>*)user;

    constexpr ENGINE::u32 Inner = 2000;

    ENGINE::JobCounter* c = ENGINE::Jobs_ParallelFor(
        0, Inner, 64,
        &Test_Scratch_InnerPF,
        total);

    ENGINE_ASSERT(c);
    ENGINE::Jobs_Wait(c);
    ENGINE::Jobs_CounterRelease(c);
}

// --- the actual test ---
static void Test_Jobs_WorkerScratch_NestedParallelFor() {
    ENGINE_LOG_INFO("Test_Jobs_WorkerScratch_NestedParallelFor...");

    constexpr ENGINE::u32 Outer = 2000;
    constexpr ENGINE::u32 Inner = 2000;

    std::atomic<ENGINE::u64> total{ 0 };

    ENGINE::JobCounter* cOuter = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(cOuter);

    for(ENGINE::u32 o = 0; o < Outer; ++o)
        ENGINE::Jobs_Submit(&Test_Scratch_OuterJob, &total, cOuter);

    ENGINE::Jobs_Wait(cOuter);
    ENGINE::Jobs_CounterRelease(cOuter);

    const ENGINE::u64 expected = (ENGINE::u64)Outer * (ENGINE::u64)Inner;
    ENGINE_ASSERT(total.load(std::memory_order_relaxed) == expected);

    ENGINE_LOG_INFO("  ok (Outer=%u Inner=%u total=%llu)",
        (unsigned)Outer, (unsigned)Inner, (unsigned long long)expected);
}

///////////////////////////////////////////////////////////////////

// ---------------- Hot Victim Storm ----------------

struct VictimStormCtx {
    std::atomic<ENGINE::u64>* ran;
    ENGINE::JobCounter* tinyCounter;
    ENGINE::u32 tinyPerSpawner;
};

static void VictimStorm_Tiny(void* p) {
    auto* ran = (std::atomic<ENGINE::u64>*)p;
    ran->fetch_add(1, std::memory_order_relaxed);
    ENGINE::CpuRelax();
}

static void VictimStorm_Spawner(void* p) {
    auto* ctx = (VictimStormCtx*)p;
    ENGINE_ASSERT(ctx && ctx->ran && ctx->tinyCounter);

    for(ENGINE::u32 i = 0; i < ctx->tinyPerSpawner; ++i) {
        ENGINE::Jobs_Submit(&VictimStorm_Tiny, ctx->ran, ctx->tinyCounter);
    }
}

static void VictimStorm_WaiterThread(std::atomic<bool>* stop, ENGINE::JobCounter* c) {
    while(!stop->load(std::memory_order_relaxed)) {
        ENGINE::Jobs_Wait(c);
        std::this_thread::yield();
    }
}

static void Test_Jobs_VictimCache_HotVictimStorm_PublicAPI() {
    ENGINE_LOG_INFO("Test_Jobs_VictimCache_HotVictimStorm_PublicAPI...");

    constexpr ENGINE::u32 SpawnerJobs = 64;
    constexpr ENGINE::u32 TinyPerSpawner = 50000;
    constexpr ENGINE::u32 WaiterThreads = 8;

    std::atomic<ENGINE::u64> ran{ 0 };

    ENGINE::JobCounter* spawnersC = ENGINE::Jobs_CounterCreate(0);
    ENGINE::JobCounter* tinyC = ENGINE::Jobs_CounterCreate(0);
    ENGINE_ASSERT(spawnersC && tinyC);

    VictimStormCtx ctx{};
    ctx.ran = &ran;
    ctx.tinyCounter = tinyC;
    ctx.tinyPerSpawner = TinyPerSpawner;

    // Waiters help drain while we're running (use tinyC: that's the real load)
    std::atomic<bool> stopWaiters{ false };
    std::thread waiters[WaiterThreads];

    for(ENGINE::u32 t = 0; t < WaiterThreads; ++t) {
        waiters[t] = std::thread(&VictimStorm_WaiterThread, &stopWaiters, tinyC);
    }

    // Submit spawners (tracked by spawnersC)
    for(ENGINE::u32 s = 0; s < SpawnerJobs; ++s) {
        ENGINE::Jobs_Submit(&VictimStorm_Spawner, &ctx, spawnersC);
    }

    // Phase 1: ensure no more tiny jobs will be created
    ENGINE::Jobs_Wait(spawnersC);
    ENGINE::Jobs_CounterRelease(spawnersC);

    // Phase 2: drain all tiny jobs
    ENGINE::Jobs_Wait(tinyC);

    stopWaiters.store(true, std::memory_order_relaxed);
    for(auto& th : waiters) th.join();

    ENGINE::Jobs_CounterRelease(tinyC);

    const ENGINE::u64 expected = (ENGINE::u64)SpawnerJobs * (ENGINE::u64)TinyPerSpawner;
    const ENGINE::u64 got = ran.load(std::memory_order_relaxed);

    ENGINE_ASSERT(got == expected);
    ENGINE_LOG_INFO("  ok (total=%llu)", (unsigned long long)expected);
}

// ---------------- Shifting Victim Phases ----------------

struct VictimShiftCtx {
    std::atomic<ENGINE::u64>* ran;
    ENGINE::JobCounter* counter;
    ENGINE::u32 tinyPerPhase;
};

static void VictimShift_Tiny(void* p) {
    auto* r = (std::atomic<ENGINE::u64>*)p;
    r->fetch_add(1, std::memory_order_relaxed);
    ENGINE::CpuRelax();
}

static void VictimShift_Spawner(void* p) {
    ENGINE_ASSERT(p);
    auto* ctx = (VictimShiftCtx*)p;
    ENGINE_ASSERT(ctx->ran);
    ENGINE_ASSERT(ctx->counter);

    for(ENGINE::u32 i = 0; i < ctx->tinyPerPhase; ++i) {
        ENGINE::Jobs_Submit(&VictimShift_Tiny, ctx->ran, ctx->counter);
    }
}

static void Test_Jobs_VictimCache_ShiftingVictim_PublicAPI() {
    ENGINE_LOG_INFO("Test_Jobs_VictimCache_ShiftingVictim_PublicAPI...");

    constexpr ENGINE::u32 Phases = 32;
    constexpr ENGINE::u32 TinyPerPhase = 150000;

    std::atomic<ENGINE::u64> ran{ 0 };

    for(ENGINE::u32 phase = 0; phase < Phases; ++phase) {
        ENGINE::JobCounter* c = ENGINE::Jobs_CounterCreate(0);
        ENGINE_ASSERT(c);

        VictimShiftCtx ctx{};
        ctx.ran = &ran;
        ctx.counter = c;
        ctx.tinyPerPhase = TinyPerPhase;

        // One spawner job: whichever worker runs it becomes the phase’s hot victim.
        ENGINE::Jobs_Submit(&VictimShift_Spawner, &ctx, c);

        ENGINE::Jobs_Wait(c);
        ENGINE::Jobs_CounterRelease(c);

        ENGINE::CpuRelax();
    }

    const ENGINE::u64 expected = (ENGINE::u64)Phases * (ENGINE::u64)TinyPerPhase;
    ENGINE_ASSERT(ran.load(std::memory_order_relaxed) == expected);

    ENGINE_LOG_INFO("  ok (phases=%u total=%llu)", (unsigned)Phases, (unsigned long long)expected);
}

////////////////////////////////////////////////////////////////////

static void RunPayloadOversizeTest() {
    using namespace ENGINE;

    // Choose something obviously bigger than your payload pool block size.
    // If your block size is 64/128, this will trip.
    constexpr u64 kTooBig = 4096;

    void* p = Jobs_PayloadAlloc(kTooBig, 16);

#if !defined(NDEBUG)
    // In debug we expect an assert before this line.
    (void)p;
#else
    ENGINE_ASSERT(p == nullptr && "Expected nullptr for oversize payload in release.");
#endif
}

struct PayloadTest1 {
    int* out = nullptr;
    int value = 0;
};

static void PayloadTest1Job(void* user) {
    using namespace ENGINE;
    PayloadTest1* p = (PayloadTest1*)user;

    *p->out = p->value;

    p->~PayloadTest1();
    Jobs_PayloadFree(p, sizeof(PayloadTest1), alignof(PayloadTest1));
}

static void RunPayloadTest1() {
    using namespace ENGINE;

    int result = 0;

    void* mem = Jobs_PayloadAlloc(sizeof(PayloadTest1), alignof(PayloadTest1));
    ENGINE_ASSERT(mem && "Jobs payload pool exhausted");

    PayloadTest1* p = new (mem) PayloadTest1{};
    p->out = &result;
    p->value = 42;

    JobCounter* c = Jobs_CounterCreate(0);
    Jobs_Submit(&PayloadTest1Job, p, c);
    Jobs_WaitAndRelease(c);

    ENGINE_ASSERT(result == 42);
    ENGINE_LOG_INFO("[SANDBOX] RunPayloadTest1 OK");
}

struct PayloadTest2 {
    std::atomic<int>* sum = nullptr;
    int add = 0;
};

static void PayloadTest2Job(void* user) {
    using namespace ENGINE;
    PayloadTest2* p = (PayloadTest2*)user;

    p->sum->fetch_add(p->add, std::memory_order_relaxed);

    p->~PayloadTest2();
    Jobs_PayloadFree(p, sizeof(PayloadTest2), alignof(PayloadTest2));
}

static void RunPayloadTest2_Stress() {
    using namespace ENGINE;

    std::atomic<int> sum{ 0 };

    // Adjust this up/down depending on how aggressive you want it.
    // If payloadPoolBlockCount is default 131072 and block size is 64+, 50000 is safe.
    const int N = 50000;

    JobCounter* c = Jobs_CounterCreate(0);

    for(int i = 0; i < N; ++i) {
        void* mem = Jobs_PayloadAlloc(sizeof(PayloadTest2), alignof(PayloadTest2));
        ENGINE_ASSERT(mem && "payload pool exhausted - increase payloadPoolBlockCount");

        PayloadTest2* p = new (mem) PayloadTest2{};
        p->sum = &sum;
        p->add = 1;

        Jobs_Submit(&PayloadTest2Job, p, c);
    }

    Jobs_WaitAndRelease(c);

    const int got = sum.load(std::memory_order_relaxed);
    ENGINE_ASSERT(got == N);

    ENGINE_LOG_INFO("[SANDBOX] RunPayloadTest2_Stress OK (N=%d)", N);
}

struct MainPostedPayload {
    std::atomic<int>* done = nullptr;
    int add = 0;
};

// Runs on MAIN thread only
static void MainPostedFn(void* user) {
    using namespace ENGINE;
    MainPostedPayload* p = (MainPostedPayload*)user;

    p->done->fetch_add(p->add, std::memory_order_relaxed);

    p->~MainPostedPayload();
    Jobs_PayloadFree(p, sizeof(MainPostedPayload), alignof(MainPostedPayload));
}

struct WorkerPostPayload {
    std::atomic<int>* done = nullptr;
};

static void WorkerPostFn(void* user) {
    using namespace ENGINE;
    WorkerPostPayload* wp = (WorkerPostPayload*)user;

    // Allocate payload for the MAIN-thread task
    void* mem = Jobs_PayloadAlloc(sizeof(MainPostedPayload), alignof(MainPostedPayload));
    ENGINE_ASSERT(mem && "payload pool exhausted");

    MainPostedPayload* mp = new (mem) MainPostedPayload{};
    mp->done = wp->done;
    mp->add = 1;

    // Post main-thread job
    Jobs_PostToMain(&MainPostedFn, mp);

    // Free worker payload
    wp->~WorkerPostPayload();
    Jobs_PayloadFree(wp, sizeof(WorkerPostPayload), alignof(WorkerPostPayload));
}

static void RunPostToMainStress() {
    using namespace ENGINE;

    std::atomic<int> done{ 0 };
    const int N = 10000;

    JobCounter* c = Jobs_CounterCreate(0);

    for(int i = 0; i < N; ++i) {
        void* mem = Jobs_PayloadAlloc(sizeof(WorkerPostPayload), alignof(WorkerPostPayload));
        ENGINE_ASSERT(mem && "payload pool exhausted");

        WorkerPostPayload* wp = new (mem) WorkerPostPayload{};
        wp->done = &done;

        Jobs_Submit(&WorkerPostFn, wp, c);
    }

    // Wait for worker jobs to finish posting to main
    Jobs_WaitAndRelease(c);

    // Now drain main-thread tasks.
    // Your runtime already pumps Jobs_PumpMain(246) per frame,
    // but in a one-shot sandbox test, pump until done == N.
    while(done.load(std::memory_order_relaxed) < N) {
        Jobs_PumpMain(0); // drain
        // If some workers are still running (unlikely after wait), help run them too:
        // (Not needed usually, but harmless if you have external producers.)
    }

    ENGINE_ASSERT(done.load(std::memory_order_relaxed) == N);
    ENGINE_LOG_INFO("[SANDBOX] RunPostToMainStress OK (N=%d)", N);
}

static void RunJobsPayloadStressSuite() {
    // Optional: RunPayloadOversizeTest(); // debug assert expected
    RunPayloadTest1();
    RunPayloadTest2_Stress();
    RunPostToMainStress();
}

///////////////////////////////////////////////////////////////////

static bool FakeLoadSuccess(
    const ENGINE::StringView& /*id*/,
    ENGINE::AssetLoadContext& /*ctx*/,
    void** outData,
    ENGINE::String& /*outError*/,
    ENGINE::Array<ENGINE::AssetHandle>& /*outDependencies*/
) {
    // Return a non-null sentinel pointer
    *outData = (void*)0x1;
    return true;
}

static bool FakeLoadFail(
    const ENGINE::StringView& /*id*/,
    ENGINE::AssetLoadContext& /*ctx*/,
    void** outData,
    ENGINE::String& outError,
    ENGINE::Array<ENGINE::AssetHandle>& /*outDependencies*/
) {
    *outData = nullptr;
    outError.assign(ENGINE::SV("Fake failure"));
    return false;
}

static void FakeUnloadCounted(void* /*data*/, ENGINE::Allocator* /*alloc*/) {
    // no-op in this test; we validate behavior via state + handle reuse
}

static const ENGINE::AssetType kTypeSuccess = {
    "FakeSuccess",
    &FakeLoadSuccess,
    &FakeUnloadCounted
};

static const ENGINE::AssetType kTypeFail = {
    "FakeFail",
    &FakeLoadFail,
    &FakeUnloadCounted
};

// Pump helper: since Runtime pumps Jobs_PumpMain(246) per frame,
// in SandboxInit() we must drain manually.
static void PumpUntilNotLoading(ENGINE::AssetManager& am, ENGINE::AssetHandle h, ENGINE::u32 maxIters = 500000) {
    using namespace ENGINE;

    u32 iters = 0;
    while(iters++ < maxIters) {
        const AssetState s = am.getState(h);
        if(s != AssetState::Loading && s != AssetState::Unloading)
            return;

        // Run main posted finalizers
        Jobs_PumpMain(0);
        // Optional: help run worker jobs too (harmless). If you don't have a public API, remove it.
        // (void)Jobs_TryExecuteOne();
    }

    ENGINE_ASSERT(false && "PumpUntilNotLoading timed out (worker jobs not progressing?)");
}

static void Test_Asset_AsyncSuccess() {
    using namespace ENGINE;

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_AsyncSuccess");

    AssetManager am;
    ENGINE_ASSERT(am.init(nullptr, 10));

    AssetHandle h = am.acquire("asset_success", &kTypeSuccess);
    ENGINE_ASSERT(h.isValid());
    ENGINE_ASSERT(am.getRefCount(h) == 1);

    // Acquire should have queued load immediately -> Loading (or Ready if insanely fast)
    AssetState s0 = am.getState(h);
    ENGINE_ASSERT(s0 == AssetState::Loading || s0 == AssetState::Ready);

    PumpUntilNotLoading(am, h);

    ENGINE_ASSERT(am.getState(h) == AssetState::Ready);
    ENGINE_ASSERT(am.getData(h) == (void*)0x1);

    am.release(h);
    am.shutdown();

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_AsyncSuccess OK");
}

static void Test_Asset_AsyncFail() {
    using namespace ENGINE;

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_AsyncFail");

    AssetManager am;
    ENGINE_ASSERT(am.init(nullptr, 10));

    AssetHandle h = am.acquire("asset_fail", &kTypeFail);
    ENGINE_ASSERT(h.isValid());

    AssetState s0 = am.getState(h);
    ENGINE_ASSERT(s0 == AssetState::Loading || s0 == AssetState::Failed);

    PumpUntilNotLoading(am, h);

    ENGINE_ASSERT(am.getState(h) == AssetState::Failed);
    ENGINE_ASSERT(am.getData(h) == nullptr);

    am.release(h);
    am.shutdown();

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_AsyncFail OK");
}

static void Test_Asset_SameId_SameHandle_Refcount() {
    using namespace ENGINE;

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_SameId_SameHandle_Refcount");

    AssetManager am;
    ENGINE_ASSERT(am.init(nullptr, 10));

    AssetHandle h1 = am.acquire("same_id", &kTypeSuccess);
    AssetHandle h2 = am.acquire("same_id", &kTypeSuccess);

    ENGINE_ASSERT(h1.isValid() && h2.isValid());
    ENGINE_ASSERT(h1.index == h2.index);
    ENGINE_ASSERT(h1.generation == h2.generation);
    ENGINE_ASSERT(am.getRefCount(h1) == 2);

    PumpUntilNotLoading(am, h1);
    ENGINE_ASSERT(am.getState(h1) == AssetState::Ready);

    am.release(h1);
    ENGINE_ASSERT(am.getRefCount(h2) == 1);

    am.release(h2);
    // stale handle now invalid; refcount query should predictably fail to 0
    ENGINE_ASSERT(am.getRefCount(h2) == 0);

    am.shutdown();
    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_SameId_SameHandle_Refcount OK");
}

static void Test_Asset_ReleaseWhileLoading_DestroysAfterFinalize() {
    using namespace ENGINE;

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_ReleaseWhileLoading_DestroysAfterFinalize");

    AssetManager am;
    ENGINE_ASSERT(am.init(nullptr, 10));

    AssetHandle h = am.acquire("release_while_loading", &kTypeSuccess);
    ENGINE_ASSERT(h.isValid());

    // Immediately release to drop refcount to 0 while likely still Loading.
    am.release(h);

    // Pump until the stale handle is invalid (i.e., entry destroyed and generation bumped),
    // or until it naturally becomes Ready/Failed (in which case release would destroy immediately).
    // We want to ensure the entry is actually destroyed before we assert generation changed.
    for(u32 i = 0; i < 500000; ++i) {
        Jobs_PumpMain(0);

        // Once destroyed, stale handle fails validation and refcount reads 0.
        // getState() will return Failed on invalid handle (your predictable path).
        if(am.getRefCount(h) == 0 && am.getState(h) == AssetState::Failed) {
            break;
        }
    }

    ENGINE_ASSERT(am.getRefCount(h) == 0 && am.getState(h) == AssetState::Failed);

    // Reacquire same id -> should reuse slot, but generation MUST differ now (since we confirmed destruction)
    AssetHandle h2 = am.acquire("release_while_loading", &kTypeSuccess);
    ENGINE_ASSERT(h2.isValid());
    ENGINE_ASSERT(h2.index == h.index);
    ENGINE_ASSERT(h2.generation != h.generation);

    PumpUntilNotLoading(am, h2);
    ENGINE_ASSERT(am.getState(h2) == AssetState::Ready);

    am.release(h2);
    am.shutdown();

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_ReleaseWhileLoading_DestroysAfterFinalize OK");
}

static void Test_Asset_ReacquireWhileUnloading_Revives() {
    using namespace ENGINE;

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_ReacquireWhileUnloading_Revives");

    AssetManager am;
    ENGINE_ASSERT(am.init(nullptr, 10));

    AssetHandle h = am.acquire("revive", &kTypeSuccess);
    ENGINE_ASSERT(h.isValid());

    // Drop to zero quickly (likely puts into Unloading)
    am.release(h);

    // Reacquire immediately — should "revive" before finalize destroys it.
    AssetHandle h2 = am.acquire("revive", &kTypeSuccess);
    ENGINE_ASSERT(h2.isValid());
    ENGINE_ASSERT(h2.index == h.index);
    ENGINE_ASSERT(h2.generation == h.generation);
    ENGINE_ASSERT(am.getRefCount(h2) == 1);

    PumpUntilNotLoading(am, h2);

    ENGINE_ASSERT(am.getState(h2) == AssetState::Ready);
    ENGINE_ASSERT(am.getData(h2) == (void*)0x1);

    am.release(h2);
    am.shutdown();

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_ReacquireWhileUnloading_Revives OK");
}

static void Test_Asset_StressManyUnique() {
    using namespace ENGINE;

    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_StressManyUnique");

    AssetManager am;
    ENGINE_ASSERT(am.init(nullptr, 10));

    static constexpr int N = 5000;

    Array<AssetHandle> handles(GetDefaultAllocator());
    handles.reserve(N);

    // Acquire many unique ids
    for(int i = 0; i < N; ++i) {
        char buf[64];
        // simple deterministic id
        // (avoid sprintf if you don’t want CRT; your build already has it. If not, replace with your own formatting)
        int n = _snprintf_s(buf, _TRUNCATE, "stress_%d", i);
        (void)n;

        AssetHandle h = am.acquire(buf, &kTypeSuccess);
        ENGINE_ASSERT(h.isValid());
        handles.push_back(h);
    }

    // Pump all to completion
    for(int i = 0; i < N; ++i) {
        PumpUntilNotLoading(am, handles[(u64)i], 500000);
        ENGINE_ASSERT(am.getState(handles[(u64)i]) == AssetState::Ready);
    }

    // Release all
    for(int i = 0; i < N; ++i) {
        am.release(handles[(u64)i]);
    }

    am.shutdown();
    ENGINE_LOG_INFO("[SANDBOX] Test_Asset_StressManyUnique OK (N=%d)", N);
}

static void RunAssetManagerPhaseBTests() {
    Test_Asset_AsyncSuccess();
    Test_Asset_AsyncFail();
    Test_Asset_SameId_SameHandle_Refcount();
    Test_Asset_ReleaseWhileLoading_DestroysAfterFinalize();
    Test_Asset_ReacquireWhileUnloading_Revives();
    Test_Asset_StressManyUnique();
}

// ----------------- Render Integration ---------------------------

struct TriangleDemo {
    ENGINE::ShaderHandle vs = {};
    ENGINE::ShaderHandle ps = {};
    ENGINE::PipelineHandle pipeline = {};
    ENGINE::MaterialHandle material = {};
    ENGINE::MeshHandle mesh = {};

    ENGINE::TextureHandle checkerTexture = {};
    ENGINE::SamplerHandle checkerSampler = {};

    ENGINE::BufferHandle passCB = {};
    ENGINE::UniformBinding passObjBinding = {};
    ENGINE::BufferHandle objectCB = {};
    ENGINE::BufferHandle materialCB = {};
};

static TriangleDemo g_triangle;

struct PassConstants {
    ENGINE::Mat4 viewProj;
};

struct ObjectConstants {
    ENGINE::Mat4 world;
};

struct TriangleVertex {
    ENGINE::Float3 position;
    ENGINE::Float4 color;
    ENGINE::Float2 uv;
};

const TriangleVertex verts[] = {
    // base
    { { -0.35f, -0.35f, -0.35f }, { 1, 0, 0, 1 }, { 0, 1 } },
    { {  0.35f, -0.35f, -0.35f }, { 0, 1, 0, 1 }, { 1, 1 } },
    { {  0.35f, -0.35f,  0.35f }, { 0, 0, 1, 1 }, { 1, 0 } },
    { { -0.35f, -0.35f,  0.35f }, { 1, 1, 0, 1 }, { 0, 0 } },

    // tip
    { {  0.0f,   0.45f,  0.0f  }, { 1, 0, 1, 1 }, { 0.5f, 0.5f } },
};

const ENGINE::u16 indices[] = {
    // base
    0, 2, 1,
    0, 3, 2,

    // sides
    0, 1, 4,
    1, 2, 4,
    2, 3, 4,
    3, 0, 4,
};

static const ENGINE::VertexAttributeDesc kTriangleLayout[] = {
    { ENGINE::VertexSemantic::Position, 0, ENGINE::VertexElementFormat::Float3, offsetof(TriangleVertex, position),  0, ENGINE::VertexInputRate::PerVertex },
    { ENGINE::VertexSemantic::Color,    0, ENGINE::VertexElementFormat::Float4, offsetof(TriangleVertex, color), 0, ENGINE::VertexInputRate::PerVertex },
    { ENGINE::VertexSemantic::TexCoord, 0, ENGINE::VertexElementFormat::Float2, offsetof(TriangleVertex, uv), 0, ENGINE::VertexInputRate::PerVertex }
};

static bool InitTriangleDemo(void* user) {
    (void)user;

    using namespace ENGINE;

    ShaderDesc vsDesc = {};
    vsDesc.path = "assets/shaders/triangle.hlsl";
    vsDesc.entry = "VS_Main";
    vsDesc.stage = ShaderStage::Vertex;
    vsDesc.debugName = "TriangleVS";

    g_triangle.vs = Render_CreateShader(vsDesc);
    if(g_triangle.vs.value == 0)
        return false;
      
    ShaderDesc psDesc = {};
    psDesc.path = "assets/shaders/triangle.hlsl";
    psDesc.entry = "PS_Main";
    psDesc.stage = ShaderStage::Pixel;
    psDesc.debugName = "TrianglePS";

    g_triangle.ps = Render_CreateShader(psDesc);
    if(g_triangle.ps.value == 0)
        return false;

    PipelineDesc pipe = {};
    pipe.vertexShader = g_triangle.vs;
    pipe.pixelShader = g_triangle.ps;
    pipe.vertexLayout.attributes = kTriangleLayout;
    pipe.vertexLayout.attributeCount = ENGINE_ARRAY_COUNT(kTriangleLayout);;
    pipe.vertexLayout.stride = sizeof(TriangleVertex);
    pipe.topology = PrimitiveTopology::TriangleList;
    pipe.colorFormat = TextureFormat::RGBA8_UNORM;
    pipe.depthFormat = TextureFormat::D32_FLOAT;
    pipe.rasterState = MakeRasterSolidNoCull();
    pipe.depthState = MakeDepthReadWrite();
    pipe.blendState = MakeBlendOpaque();
    pipe.debugName = "TrianglePipeline";

    g_triangle.pipeline = Render_CreateGraphicsPipeline(pipe);
    if(g_triangle.pipeline.value == 0)
        return false;


    // Texture and Material Creation
    const ENGINE::u32 checkerPixels[4] = {
    0xFFFF00FFu, 0xFF00FFFFu,
    0xFF00FFFFu, 0xFFFF00FFu,
    };

    TextureDesc texDesc = MakeTexture2DDesc(
        2,
        2,
        TextureFormat::RGBA8_UNORM,
        checkerPixels,
        sizeof(checkerPixels),
        "CheckerTexture");

    g_triangle.checkerTexture = Render_CreateTexture2D(texDesc);

    if(g_triangle.checkerTexture.value == 0)
        return false;

    SamplerDesc sampDesc = MakeNearestClampSamplerDesc("CheckerNearestSampler");

    g_triangle.checkerSampler = Render_CreateSampler(sampDesc);

    if(g_triangle.checkerSampler.value == 0)
        return false;



    MaterialDesc matDesc = {};
    matDesc.pipeline = g_triangle.pipeline;

    SetMaterialTexture(matDesc, MaterialTextureSlot::BaseColor, g_triangle.checkerTexture, g_triangle.checkerSampler);
    matDesc.debugName = "PyramidMaterial";

    matDesc.constants.baseColorFactor = { 0.0f, 1.0f, 0.0f, 1.0f };
    matDesc.constants.emissiveFactor = { 1.0f, 0.0f, 0.0f, 1.0f };

    g_triangle.materialCB = Render_CreateBuffer(MakeConstantBufferDesc(64 * 1024, nullptr, "TriangleMaterialUniforms", ENGINE::BufferUploadMode::PersistentArena));

    if(g_triangle.materialCB.value == 0)
        return false;

    matDesc.uniformBuffer = g_triangle.materialCB;

    g_triangle.material = Render_CreateMaterial(matDesc);
    if(g_triangle.material.value == 0)
        return false;

    // Mesh Creation

    MeshDesc mesh = {};
    mesh.vertexData = verts;
    mesh.vertexCount = ENGINE_ARRAY_COUNT(verts);
    mesh.vertexStride = sizeof(TriangleVertex);
    mesh.vertexLayout.attributes = kTriangleLayout;
    mesh.vertexLayout.attributeCount = ENGINE_ARRAY_COUNT(kTriangleLayout);
    mesh.vertexLayout.stride = sizeof(TriangleVertex);

    mesh.indexData = indices;
    mesh.indexCount = ENGINE_ARRAY_COUNT(indices);
    mesh.indexFormat = ENGINE::IndexFormat::UInt16;

    mesh.topology = PrimitiveTopology::TriangleList;
    mesh.debugName = "PyramidMesh";

    g_triangle.mesh = Render_CreateMesh(mesh);
    if(g_triangle.mesh.value == 0)
        return false;

    //Constant Buffer Creation

    g_triangle.passCB = Render_CreateBuffer(MakeConstantBufferDesc(64 * 1024, nullptr, "TrianglePassUniforms", ENGINE::BufferUploadMode::PersistentArena));
    g_triangle.objectCB = Render_CreateBuffer(MakeConstantBufferDesc(64 * 1024, nullptr, "TriangleObjectUniforms"));

    if(g_triangle.passCB.value == 0 || g_triangle.objectCB.value == 0)
        return false;

    const float aspect = Render_GetHeight() != 0 ? static_cast<float>(Render_GetWidth()) / static_cast<float>(Render_GetHeight()) : 1.0f;

    Mat4 view = Mat4LookAtRH(
        { 0.0f, 0.0f, 2.0f },
        { 0.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f });

    Mat4 proj = Mat4PerspectiveFovRH(
        kPi / 3.0f,
        aspect,
        0.1f,
        100.0f);

    Mat4 world = Mat4Translation(0.0f, 0.0f, 0.0f);
    Mat4 viewProj = Mat4Multiply(view, proj);

    PassConstants pass = {};
    pass.viewProj = Mat4Transpose(viewProj);

    g_triangle.passObjBinding = Render_UploadUniformBufferData(g_triangle.passCB, &pass, sizeof(pass));

    return true;
}

static void ShutdownTriangleDemo(void* user) {
    (void)user;
    using namespace ENGINE;

    Render_DestroyBuffer(g_triangle.objectCB);
    Render_DestroyBuffer(g_triangle.passCB);
    Render_DestroyBuffer(g_triangle.materialCB);
    Render_DestroyMesh(g_triangle.mesh);

    Render_DestroySampler(g_triangle.checkerSampler);
    Render_DestroyTexture(g_triangle.checkerTexture);
    Render_DestroyMaterial(g_triangle.material);
    Render_DestroyPipeline(g_triangle.pipeline);
    Render_DestroyShader(g_triangle.ps);
    Render_DestroyShader(g_triangle.vs);

    g_triangle = {};
}

static void TickTriangleDemo(void* user, ENGINE::f64 dt) {
    (void)user;
    static float angle = 0.0f;
    angle += static_cast<float>(dt) * 1.5f;

    using namespace ENGINE;

    //PassConstants pass = {};

    //const float aspect = Render_GetHeight() != 0 ? static_cast<float>(Render_GetWidth()) / static_cast<float>(Render_GetHeight()) : 1.0f;

    //Mat4 view = Mat4LookAtRH(
    //    { 0.0f, 0.0f, 2.0f },
    //    { 0.0f, 0.0f, 0.0f },
    //    { 0.0f, 1.0f, 0.0f });

    //Mat4 proj = Mat4PerspectiveFovRH(
    //    kPi / 3.0f,
    //    aspect,
    //    0.1f,
    //   100.0f);

    //Mat4 world = Mat4Translation(0.0f, 0.0f, 0.0f);
    //Mat4 viewProj = Mat4Multiply(view, proj);

    //pass.viewProj = Mat4Transpose(viewProj);

    ObjectConstants obj0 = {};
    ObjectConstants obj1 = {};

    ENGINE::Mat4 rot = ENGINE::Mat4RotationY(angle);

    ENGINE::Mat4 world0 = ENGINE::Mat4Multiply(rot, ENGINE::Mat4Translation(-0.55f, 0.0f, 0.0f));
    ENGINE::Mat4 world1 = ENGINE::Mat4Multiply(ENGINE::Mat4RotationY(-angle), ENGINE::Mat4Translation(0.55f, 0.0f, 0.0f));

    obj0.world = ENGINE::Mat4Transpose(world0);
    obj1.world = ENGINE::Mat4Transpose(world1);

    //UniformBinding passBinding = Render_UploadUniformData(g_triangle.passCB, &pass, sizeof(pass));
    UniformBinding obj0Binding = Render_UploadUniformBufferData(g_triangle.objectCB, &obj0, sizeof(obj0));
    UniformBinding obj1Binding = Render_UploadUniformBufferData(g_triangle.objectCB, &obj1, sizeof(obj1));

    DrawItem item0 = {};
    item0.mesh = g_triangle.mesh;
    item0.material = g_triangle.material;
    item0.passUniforms = g_triangle.passObjBinding;//passBinding;
    item0.objectUniforms = obj0Binding;
    Render_Submit(item0);

    DrawItem item1 = {};
    item1.mesh = g_triangle.mesh;
    item1.material = g_triangle.material;
    item1.passUniforms = g_triangle.passObjBinding; // reuse same pass binding
    item1.objectUniforms = obj1Binding;
    Render_Submit(item1);
}

// ----------------- Main API Integration ---------------------------

struct SandboxState {
    ENGINE::Runtime* rt = nullptr;
    double accum = 0.0;
    int ticks = 0;

    
};

static bool SandboxInit(void* user) {
    auto* s = static_cast<SandboxState*>(user);
    (void)s;


    ENGINE_LOG_INFO("SandboxInit");
    
    ENGINE_ASSERT(ENGINE::Jobs_IsInitialized() && "Runtime should have initialized Jobs before SandboxInit");

    //Test_Jobs_NestedParallelFor_Pyramid();
    //Test_Jobs_SharedCounter_ProducersWaiters();
    //Test_Jobs_DequePressure_SpillAndSteal();

    //Test_Jobs_WorkerScratch_ResetPerJob();   
    //Test_Jobs_WorkerScratch_AlignmentAndMix();
    //Test_Jobs_WorkerScratch_NestedParallelFor();

    //Test_Jobs_VictimCache_HotVictimStorm_PublicAPI();
    //Test_Jobs_VictimCache_ShiftingVictim_PublicAPI();

    // The recursion test is HEAVY; run it alone at first.
    //Test_Jobs_RecursiveFanOut();

    //RunJobsPayloadStressSuite();

    //Sandbox_AssetManagerSelfTest();
    RunAssetManagerPhaseBTests();

    ENGINE_LOG_INFO("All Jobs stress tests passed.");

    return true;
}
 
static void SandboxTick(void* user, ENGINE::f64 dt) {    
    auto* s = static_cast<SandboxState*>(user);

    const auto& in = ENGINE::PLATFORM::InputGetState();
    if(in.keyPressed[VK_ESCAPE] && s->rt) {
        s->rt->requestQuit(0);
        return;
    }

    /*
    // --- Frame scratch allocation demo (uses frame arena when enabled) ---
    if(s->rt) {
        ENGINE::Allocator* fa = s->rt->frameAllocator();

        // Build a transient "visible list" each frame (mock render prep).
        ENGINE::Array<ENGINE::u32> visible(fa);
        visible.reserve(1024);

        for(ENGINE::u32 i = 0; i < 500; ++i) {
            if((i % 7u) == 0u) {
                visible.push_back(i);
            }
        }

        // Print occasionally to avoid spam
        static int s_printCountdown = 0;
        if(s_printCountdown-- <= 0) {
            ENGINE_LOG_INFO("Visible count (scratch): %llu", (unsigned long long)visible.size());
            s_printCountdown = 60; // about once per second-ish with throttle
        }
    }

    if(s->rt && s->rt->hasFrameArena()) {
        static int memPrintCountdown = 0;
        if(memPrintCountdown-- <= 0) {

            const ENGINE::u64 used = s->rt->frameArenaUsed();
            const ENGINE::u64 cap = s->rt->frameArenaCapacity();

            ENGINE_LOG_INFO(
                "FrameArena: used %llu / %llu bytes (%.2f%%)",
                (unsigned long long)used,
                (unsigned long long)cap,
                cap ? (100.0 * double(used) / double(cap)) : 0.0
            );

            memPrintCountdown = 60;
        }
    }
    // -------------------------------------------------------------
    */

    /*
    if(in.keyPressed['W']) ENGINE_LOG_INFO("W pressed");
    if(in.mouseDeltaX || in.mouseDeltaY) ENGINE_LOG_INFO("mouse delta: %d %d", in.mouseDeltaX, in.mouseDeltaY);

    static bool printed = false;
    const auto& p0 = ENGINE::PLATFORM::InputGetGamepad(0);

    if(!printed && p0.connected) { 
        ENGINE_LOG_INFO("Pad0 connected"); 
        printed = true; 
    }
    if(printed && !p0.connected) {
        ENGINE_LOG_INFO("Pad0 disconnected");
        printed = false;
    }
    if(p0.connected && (p0.buttonsDown & XINPUT_GAMEPAD_A)) {
        ENGINE_LOG_INFO("Pad0: A pressed");
    }
    if(p0.connected && (p0.buttonsPressed & XINPUT_GAMEPAD_A)) {
        ENGINE::PLATFORM::InputSetGamepadVibration(0, 1.0f, 1.0f);
    }
    if(p0.connected && (p0.buttonsReleased & XINPUT_GAMEPAD_A)) {
        ENGINE::PLATFORM::InputSetGamepadVibration(0, 0.0f, 0.0f);
    }
    if(p0.connected && (p0.lx != 0.0f || p0.ly != 0.0f)) {
        ENGINE_LOG_INFO("Pad0 left stick: %.2f %.2f", p0.lx, p0.ly);
    }

    // --- Batch char events into per-frame scratch array (engine-style) ---
    if(s->rt) {
        ENGINE::Allocator* fa = s->rt->frameAllocator();

        ENGINE::Array<ENGINE::u32> chars(fa);
        chars.reserve(64); // typical small burst; adjust as you like

        ENGINE::u32 ch = 0;
        while(ENGINE::PLATFORM::InputPopChar(ch)) {
            chars.push_back(ch);
        }

        // Process in a second pass (decoupled from input collection)
        for(ENGINE::u64 i = 0; i < chars.size(); ++i) {
            ENGINE_LOG_INFO("char: %u", chars[i]);
        }
    }
    else {
        // Fallback: should never happen in your current setup, but safe
        ENGINE::u32 ch = 0;
        while(ENGINE::PLATFORM::InputPopChar(ch)) {
            ENGINE_LOG_INFO("char: %u", ch);
        }
    }*/
}

static void SandboxShutdown(void* user) {
    (void)user;
    ENGINE_LOG_INFO("SandboxShutdown");
    ENGINE_LOG_INFO("=== RUN END ===");
}

static int SandboxMain(void* nativeInstance) {
    ENGINE_LOG_INFO("=== RUN START ===");

    ENGINE::Runtime rt;
    ENGINE::RuntimeDesc desc;
    desc.title = L"Engine Sandbox";
    desc.memory.initCallbackReserve = 8;
    desc.memory.preTickReserve = 16;
    desc.memory.tickReserve = 16;
    desc.memory.postTickReserve = 16;
    desc.memory.shutdownCallbackReserve = 8;
    desc.memory.frameArenaSize = 2 * 1024 * 1024; // 2MB
    desc.jobs.workerCount = 16;
    //desc.config.enableThrottle = false;
    rt.setDesc(desc);  

    SandboxState state{};
    state.rt = &rt;

    rt.addInit(&SandboxInit, &state);
    rt.addInit(&InitTriangleDemo, &state);
    rt.addTick(&SandboxTick, &state);
    rt.addTick(&TickTriangleDemo, &state);
    rt.addShutdown(&ShutdownTriangleDemo, &state);
    rt.addShutdown(&SandboxShutdown, &state);

    return rt.run(nativeInstance);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    return ENGINE::RunEngine(reinterpret_cast<void*>(hInst), &SandboxMain);
}