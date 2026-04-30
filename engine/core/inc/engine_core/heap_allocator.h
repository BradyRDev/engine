#ifndef ENGINE_HEAP_ALLOCATOR_H_
#define ENGINE_HEAP_ALLOCATOR_H_

#include <engine_core/memory.h>

namespace ENGINE {
    // Aligned heap allocator (CRT-backed)
    Allocator* GetHeapAllocator();
}

#endif