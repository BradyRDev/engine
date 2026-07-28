#ifndef ENGINE_RENDER_HANDLES_H_
#define ENGINE_RENDER_HANDLES_H_

#include <core/types.h>

namespace ENGINE {

    enum class RenderHandleType : Core::u8 {
        Invalid = 0,
        Buffer,
        Shader,
        Pipeline,
        PipelineLayout,
        Mesh,
        Texture,
        Sampler,
        Material
    };

    enum class RenderHandleSubType : Core::u8 {
        None = 0,

        // Buffer
        VertexBuffer,
        IndexBuffer,
        ConstantBuffer,
        UploadBuffer,

        // Shader
        VertexShader,
        PixelShader,
        GeometryShader,
        HullShader,
        DomainShader,
        ComputeShader
    };

    struct RenderHandle {
        Core::u64 value = 0;
    };

    inline bool IsValidHandleValue(Core::u64 value) {
        return value != 0;
    }

    inline Core::u64 MakeRenderHandleValue(RenderHandleType type, RenderHandleSubType subtype, Core::u16 generation, Core::u32 index) {
        if(type == RenderHandleType::Invalid || generation == 0 || index == 0)
            return 0;

        return
            (static_cast<Core::u64>(static_cast<Core::u8>(type)) << 56) |
            (static_cast<Core::u64>(static_cast<Core::u8>(subtype)) << 48) |
            (static_cast<Core::u64>(generation) << 32) |
            static_cast<Core::u64>(index);
    }

    inline RenderHandleType GetRenderHandleType(Core::u64 value) {
        return static_cast<RenderHandleType>((value >> 56) & 0xFFu);
    }

    inline RenderHandleSubType GetRenderHandleSubType(Core::u64 value) {
        return static_cast<RenderHandleSubType>((value >> 48) & 0xFFu);
    }

    inline Core::u16 GetRenderHandleGeneration(Core::u64 value) {
        return static_cast<Core::u16>((value >> 32) & 0xFFFFu);
    }

    inline Core::u32 GetRenderHandleIndex(Core::u64 value) {
        return static_cast<Core::u32>(value & 0xFFFFFFFFu);
    }

    inline bool IsRenderHandleType(RenderHandle h, RenderHandleType type) {
        return h.value != 0 && GetRenderHandleType(h.value) == type;
    }

    inline bool IsRenderHandleSubType(RenderHandle h, RenderHandleSubType subtype) {
        return h.value != 0 && GetRenderHandleSubType(h.value) == subtype;
    }

    using BufferHandle = RenderHandle;
    using ShaderHandle = RenderHandle;
    using MeshHandle = RenderHandle;
    using PipelineHandle = RenderHandle;
    using PipelineLayoutHandle = RenderHandle;
    using TextureHandle = RenderHandle;
    using MaterialHandle = RenderHandle;
    using SamplerHandle = RenderHandle;
    using FontHandle = RenderHandle;

}


#endif