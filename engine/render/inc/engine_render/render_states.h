#ifndef ENGINE_RENDER_STATES_H_
#define ENGINE_RENDER_STATES_H_

#include <core/types.h>

namespace ENGINE {

    enum class FillMode : Core::u8 {
        Solid = 0,
        Wireframe
    };

    enum class CullMode : Core::u8 {
        None = 0,
        Front,
        Back
    };

    enum class CompareOp : Core::u8 {
        Never = 0,
        Less,
        Equal,
        LessEqual,
        Greater,
        NotEqual,
        GreaterEqual,
        Always
    };

    enum class StencilOp : Core::u8 {
        Keep = 0,
        Zero,
        Replace,
        IncrementClamp,
        DecrementClamp,
        Invert,
        IncrementWrap,
        DecrementWrap
    };

    enum class BlendFactor : Core::u8 {
        Zero = 0,
        One,
        SrcColor,
        InvSrcColor,
        SrcAlpha,
        InvSrcAlpha,
        DstColor,
        InvDstColor,
        DstAlpha,
        InvDstAlpha
    };

    enum class BlendOp : Core::u8 {
        Add = 0,
        Subtract,
        ReverseSubtract,
        Min,
        Max
    };

    enum class ColorWriteMask : Core::u8 {
        None = 0,
        Red = 1 << 0,
        Green = 1 << 1,
        Blue = 1 << 2,
        Alpha = 1 << 3,
        All = Red | Green | Blue | Alpha
    };

    struct RasterStateDesc {
        FillMode fillMode = FillMode::Solid;
        CullMode cullMode = CullMode::Back;
        bool frontCounterClockwise = false;
        bool depthClipEnable = true;

        bool multisampleEnable = false;
        bool antialiasedLineEnable = false;

        Core::i32 depthBias = 0;
        Core::f32 depthBiasClamp = 0.0f;
        Core::f32 slopeScaledDepthBias = 0.0f;
    };

    struct StencilFaceDesc {
        StencilOp failOp = StencilOp::Keep;
        StencilOp depthFailOp = StencilOp::Keep;
        StencilOp passOp = StencilOp::Keep;
        CompareOp compareOp = CompareOp::Always;
    };

    struct DepthStateDesc {
        bool enable = true;
        bool writeEnable = true;
        CompareOp compareOp = CompareOp::Less;

        bool stencilEnable = false;
        Core::u8 stencilReadMask = 0xFF;
        Core::u8 stencilWriteMask = 0xFF;

        StencilFaceDesc frontFace = {};
        StencilFaceDesc backFace = {};
    };

    struct RenderTargetBlendDesc {
        bool enable = false;

        BlendFactor srcColor = BlendFactor::One;
        BlendFactor dstColor = BlendFactor::Zero;
        BlendOp colorOp = BlendOp::Add;

        BlendFactor srcAlpha = BlendFactor::One;
        BlendFactor dstAlpha = BlendFactor::Zero;
        BlendOp alphaOp = BlendOp::Add;

        Core::u8 colorWriteMask = static_cast<Core::u8>(ColorWriteMask::All);
    };

    struct BlendStateDesc {
        bool alphaToCoverageEnable = false;
        bool independentBlendEnable = false;
        RenderTargetBlendDesc renderTarget[1] = {};
    };

    // ---------------------------------------------------------------------
    // Raster presets
    // ---------------------------------------------------------------------

    inline RasterStateDesc MakeRasterSolidBackCull() {
        RasterStateDesc d = {};
        d.fillMode = FillMode::Solid;
        d.cullMode = CullMode::Back;
        d.frontCounterClockwise = false;
        d.depthClipEnable = true;
        return d;
    }

    inline RasterStateDesc MakeRasterSolidNoCull() {
        RasterStateDesc d = {};
        d.fillMode = FillMode::Solid;
        d.cullMode = CullMode::None;
        d.frontCounterClockwise = false;
        d.depthClipEnable = true;
        return d;
    }

    inline RasterStateDesc MakeRasterWireframe() {
        RasterStateDesc d = {};
        d.fillMode = FillMode::Wireframe;
        d.cullMode = CullMode::Back;
        d.frontCounterClockwise = false;
        d.depthClipEnable = true;
        return d;
    }

    inline RasterStateDesc MakeRasterWireframeNoCull() {
        RasterStateDesc d = {};
        d.fillMode = FillMode::Wireframe;
        d.cullMode = CullMode::None;
        d.frontCounterClockwise = false;
        d.depthClipEnable = true;
        return d;
    }

    // ---------------------------------------------------------------------
    // Depth presets
    // ---------------------------------------------------------------------

    inline DepthStateDesc MakeDepthReadWrite() {
        DepthStateDesc d = {};
        d.enable = true;
        d.writeEnable = true;
        d.compareOp = CompareOp::Less;
        return d;
    }

    inline DepthStateDesc MakeDepthReadOnly() {
        DepthStateDesc d = {};
        d.enable = true;
        d.writeEnable = false;
        d.compareOp = CompareOp::LessEqual;
        return d;
    }

    inline DepthStateDesc MakeDepthDisabled() {
        DepthStateDesc d = {};
        d.enable = false;
        d.writeEnable = false;
        d.compareOp = CompareOp::Always;
        return d;
    }

    // ---------------------------------------------------------------------
    // Blend presets
    // ---------------------------------------------------------------------

    inline BlendStateDesc MakeBlendOpaque() {
        BlendStateDesc d = {};
        d.alphaToCoverageEnable = false;
        d.independentBlendEnable = false;
        d.renderTarget[0].enable = false;
        d.renderTarget[0].srcColor = BlendFactor::One;
        d.renderTarget[0].dstColor = BlendFactor::Zero;
        d.renderTarget[0].colorOp = BlendOp::Add;
        d.renderTarget[0].srcAlpha = BlendFactor::One;
        d.renderTarget[0].dstAlpha = BlendFactor::Zero;
        d.renderTarget[0].alphaOp = BlendOp::Add;
        d.renderTarget[0].colorWriteMask = static_cast<Core::u8>(ColorWriteMask::All);
        return d;
    }

    inline BlendStateDesc MakeBlendAlpha() {
        BlendStateDesc d = {};
        d.alphaToCoverageEnable = false;
        d.independentBlendEnable = false;
        d.renderTarget[0].enable = true;
        d.renderTarget[0].srcColor = BlendFactor::SrcAlpha;
        d.renderTarget[0].dstColor = BlendFactor::InvSrcAlpha;
        d.renderTarget[0].colorOp = BlendOp::Add;
        d.renderTarget[0].srcAlpha = BlendFactor::One;
        d.renderTarget[0].dstAlpha = BlendFactor::InvSrcAlpha;
        d.renderTarget[0].alphaOp = BlendOp::Add;
        d.renderTarget[0].colorWriteMask = static_cast<Core::u8>(ColorWriteMask::All);
        return d;
    }

    inline BlendStateDesc MakeBlendAdditive() {
        BlendStateDesc d = {};
        d.alphaToCoverageEnable = false;
        d.independentBlendEnable = false;
        d.renderTarget[0].enable = true;
        d.renderTarget[0].srcColor = BlendFactor::SrcAlpha;
        d.renderTarget[0].dstColor = BlendFactor::One;
        d.renderTarget[0].colorOp = BlendOp::Add;
        d.renderTarget[0].srcAlpha = BlendFactor::One;
        d.renderTarget[0].dstAlpha = BlendFactor::One;
        d.renderTarget[0].alphaOp = BlendOp::Add;
        d.renderTarget[0].colorWriteMask = static_cast<Core::u8>(ColorWriteMask::All);
        return d;
    }
}

#endif