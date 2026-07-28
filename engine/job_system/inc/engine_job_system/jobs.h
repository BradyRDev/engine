#ifndef ENGINE_JOBS_H_
#define ENGINE_JOBS_H_

#include <core/memory.h>
#include <engine_job_system/job_config.h>
#include <engine_job_system/job_types.h>

namespace ENGINE {

    // Lifecycle
    bool Jobs_Init(const JobSystemConfig& cfg, Memory::Allocator* alloc = nullptr);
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
    u32 Jobs_PumpMain(u32 maxTasks = 0);

    // ---- Payload pool helpers ----
    // Allocate/free small job payloads from the job system's payload pool.
    void* Jobs_PayloadAlloc(u64 size, u64 align);
    void  Jobs_PayloadFree(void* p, u64 size, u64 align);

    // ---- State ----
    bool Jobs_IsStopping();

    // Counters
    JobCounter* Jobs_CounterCreate(i32 initial = 0);
    void Jobs_CounterAdd(JobCounter* c, i32 delta);
    void Jobs_CounterRelease(JobCounter* c);

    void Jobs_Wait(JobCounter* c);
    void Jobs_WaitAndRelease(JobCounter* c);

    // Utilities
    using ParallelForFunc = void(*)(u32 index, void* user);
    JobCounter* Jobs_ParallelFor(u32 begin, u32 end, u32 grainSize, ParallelForFunc fn, void* user);
    Memory::Allocator* Jobs_GetScratchAllocator();

    // Debug / query (optional)
    bool Jobs_IsInitialized();

} // namespace ENGINE

#endif