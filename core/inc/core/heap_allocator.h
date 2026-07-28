#ifndef CORE_HEAP_ALLOCATOR_H_
#define CORE_HEAP_ALLOCATOR_H_

#include <core/memory.h>

namespace Memory {
    // Aligned heap allocator (CRT-backed)
    Allocator* GetHeapAllocator();
}

#endif