#ifndef ENGINE_JOBS_H_
#define ENGINE_JOBS_H_

#include <core/memory.h>
#include <engine_job_system/job_config.h>
#include <engine_job_system/job_types.h>

namespace ENGINE {

    // Lifecycle
    bool Jobs_Init(const JobSystemConfig& cfg, Core::Allocator* alloc = nullptr);
    void Jobs_Shutdown();

    // Submission
    void Jobs_Submit(JobFunc fn, void* user);
    void Jobs_Submit(JobFunc fn, void* user, JobCounter* counter);

    // ---- Main thread work ----
    // Post work that MUST execute on the main thread (worker0).
    void Jobs_PostToMain(JobFunc fn, void* user);
    void Jobs_PostToMain(JobFunc fn, void* user, JobCounter* counter);

    // Pump and execute main-thread jobs.
    // - Must be called from the main thread.
    // - If maxTasks == 0 => pump until empty.
    // Returns number of tasks executed.
    Core::u32 Jobs_PumpMain(Core::u32 maxTasks = 0);

    // ---- Payload pool helpers ----
    // Allocate/free small job payloads from the job system's payload pool.
    void* Jobs_PayloadAlloc(Core::u64 size, Core::u64 align);
    void  Jobs_PayloadFree(void* p, Core::u64 size, Core::u64 align);

    // ---- State ----
    bool Jobs_IsStopping();

    // Counters
    JobCounter* Jobs_CounterCreate(Core::i32 initial = 0);
    void Jobs_CounterAdd(JobCounter* c, Core::i32 delta);
    void Jobs_CounterRelease(JobCounter* c);

    void Jobs_Wait(JobCounter* c);
    void Jobs_WaitAndRelease(JobCounter* c);

    // Utilities
    using ParallelForFunc = void(*)(Core::u32 index, void* user);
    JobCounter* Jobs_ParallelFor(Core::u32 begin, Core::u32 end, Core::u32 grainSize, ParallelForFunc fn, void* user);
    Core::Allocator* Jobs_GetScratchAllocator();

    // Debug / query (optional)
    bool Jobs_IsInitialized();

} // namespace ENGINE

#endif