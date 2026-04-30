#ifndef ENGINE_CONFIG_H_
#define ENGINE_CONFIG_H_

#include <engine_core/types.h>

namespace ENGINE {

    struct EngineConfig {
        // Clamp big dt spikes (debugger pause, alt-tab, resize stalls)
        f64 maxDeltaSeconds = 0.25;

        // Optional throttle (temporary frame limiter)
        bool enableThrottle = true;
        u32 throttleMs = 1;
    };

}

#endif