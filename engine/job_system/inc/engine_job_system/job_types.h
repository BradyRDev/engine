#ifndef ENGINE_JOB_TYPES_H_
#define ENGINE_JOB_TYPES_H_

#include <engine_core/types.h>

namespace ENGINE {

    struct JobCounter;

    using JobFunc = void(*)(void*);

    struct Job {
        JobFunc fn = nullptr;
        void* user = nullptr;
        JobCounter* counter = nullptr;
    };

} // namespace ENGINE

#endif