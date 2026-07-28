#ifndef CORE_MATH_TYPES_H_
#define CORE_MATH_TYPES_H_

#include <core/types.h>

namespace Core {
	
    struct Float2 {
        f32 x = 0.0f;
        f32 y = 0.0f;
    };

    struct Float3 {
        f32 x = 0.0f;
        f32 y = 0.0f;
        f32 z = 0.0f;
    };

    struct Float4 {
        f32 x = 0.0f;
        f32 y = 0.0f;
        f32 z = 0.0f;
        f32 w = 0.0f;
    };

    struct Mat4 {
        f32 m[16] = {
            0.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 0.0f
        };
    };
}

#endif