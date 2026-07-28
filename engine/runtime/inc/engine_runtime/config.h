#ifndef ENGINE_CONFIG_H_
#define ENGINE_CONFIG_H_

#include <core/types.h>

namespace ENGINE {

    struct RuntimeConfig {
        // Clamp big dt spikes (debugger pause, alt-tab, resize stalls)
        Core::f64 maxDeltaSeconds = 0.25;

        // Optional throttle (temporary frame limiter)
        bool enableThrottle = true;
        Core::u32 throttleMs = 1;
    };

}

#endif