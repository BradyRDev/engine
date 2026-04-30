#ifndef ENGINE_MATH_TYPES_H_
#define ENGINE_MATH_TYPES_H_

#include <engine_core/types.h>

namespace ENGINE {
	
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

#endif // !ENGINE_MATH_TYPES_H_
