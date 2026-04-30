#ifndef ENGINE_RENDER_FORMATS_H_
#define ENGINE_RENDER_FORMATS_H_

#include <engine_core/types.h>
#include <engine_core/math_types.h>

namespace ENGINE {

    struct VertexPC {
        Float3 position;
        Float4 color;
    };

    struct VertexPNUV {
        Float3 position;
        Float3 normal;
        Float2 uv;
    };

    struct VertexPNTUV {
        Float3 position;
        Float3 normal;
        Float4 tangent;
        Float2 uv;
    };

    struct PassConstants {
        Mat4 viewProj;
    };

    struct ObjectConstants {
        Mat4 world;
    };

    // Vertex Buffer Structs
    struct TriangleVertex {
        float position[3];
        float color[4];
    };
}


#endif