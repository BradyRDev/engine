#ifndef ENGINE_JOB_CONFIG_H_
#define ENGINE_JOB_CONFIG_H_

#include <engine_core/types.h>

namespace ENGINE {

    struct JobSystemConfig {
        u32 workerCount = 0;          // 0 => auto (hw_concurrency)
        u32 workerDequeCapacity = 4096; // pow2 strongly recommended
        u32 injectQueueCapacity = 65536; // pow2 strongly recommended
        u32 counterPoolCapacity = 8192;

        u32 payloadPoolBlockSize = 128;
        u32 payloadPoolBlockCount = 131072;

        u64 workerScratchBytes = 512 * 1024;   // 0 => disabled
        u64 workerScratchAlign = 16;           // optional, default 16
    };

} // namespace ENGINE

#endif