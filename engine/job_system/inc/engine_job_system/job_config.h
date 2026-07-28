#ifndef ENGINE_JOB_CONFIG_H_
#define ENGINE_JOB_CONFIG_H_

#include <core/types.h>

namespace ENGINE {

    struct JobSystemConfig {
        Core::u32 workerCount = 0;              // 0 => auto (hw_concurrency)
        Core::u32 workerDequeCapacity = 4096;   // pow2 strongly recommended
        Core::u32 injectQueueCapacity = 65536;  // pow2 strongly recommended
        Core::u32 counterPoolCapacity = 8192;

        Core::u32 payloadPoolBlockSize = 128;
        Core::u32 payloadPoolBlockCount = 131072;

        Core::u64 workerScratchBytes = 512 * 1024;   // 0 => disabled
        Core::u64 workerScratchAlign = 16;           // optional, default 16
    };

} // namespace ENGINE

#endif