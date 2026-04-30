#ifndef ENGINE_CLOCK_H_
#define ENGINE_CLOCK_H_

#include <engine_core/types.h>

namespace ENGINE {

    class Clock {
    public:
        void init();

        // Absolute time since Init(), in seconds
        f64 nowSeconds() const;

        // Delta time since last Tick(), in seconds (clamped)
        f64 tick();

        void setMaxDeltaSeconds(f64 maxDt) { m_maxDt = maxDt; }

    private:
        i64 m_qpcFreq = 0;        // ticks per second
        i64 m_startCounter = 0;   // QPC at init
        i64 m_prevCounter = 0;    // QPC at last tick
        f64 m_maxDt = 0.1;        // clamp dt (100ms default)

#if !defined(NDEBUG)
        bool m_initialized = false;
#endif
    };
}


#endif