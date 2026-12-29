//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>

namespace engine {
    enum class TextureFormat : uint8_t {
        None = 0,
        R8,
        RGB8,
        RGBA8,
        SRGBA8,
        R32F,
        RGBA16F,
        RGBA32F,
        R32_UINT,
        Depth24Stencil8,
        Depth32F
    };

    enum class TextureFilter : uint8_t {
        Nearest,
        Linear
    };

    enum class TextureWrap : uint8_t {
        Repeat,
        ClampToEdge,
        MirroredRepeat,
        Border
    };

    enum class ImageAccess : uint8_t {
        ReadOnly,
        WriteOnly,
        ReadWrite
    };

    enum class PrimitiveTopology : uint8_t {
        Triangles,
        Lines,
        LineStrip,
        Points
    };

    enum class IndexType : uint8_t {
        UInt16,
        UInt32
    };

    enum class DepthFunc : uint8_t {
        Less,
        LessEqual,
        Greater,
        GreaterEqual,
        Equal,
        NotEqual,
        Always,
        Never
    };

    enum class BlendMode : uint8_t {
        None,
        Alpha,              // SrcAlpha, OneMinusSrcAlpha
        PremultipliedAlpha, // One, OneMinusSrcAlpha
        Additive,           // One, One
        Multiply            // DstColor, Zero
    };

    enum class CullMode : uint8_t {
        None,
        Back,
        Front,
        FrontAndBack
    };

    enum class FrontFace : uint8_t {
        CounterClockwise,
        Clockwise
    };

    enum class ClearFlags : uint8_t {
        None       = 0,
        Color      = 1 << 0,
        Depth      = 1 << 1,
        Stencil    = 1 << 2,
        ColorDepth = Color | Depth,
        All        = Color | Depth | Stencil
    };

    constexpr ClearFlags operator|(ClearFlags a, ClearFlags b) noexcept {
        return static_cast<ClearFlags>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
    }

    constexpr bool has_flag(ClearFlags value, ClearFlags flag) noexcept {
        return (static_cast<uint8_t>(value) & static_cast<uint8_t>(flag)) != 0;
    }

    enum class MemoryBarrier : uint16_t {
        None              = 0,
        ShaderStorage     = 1 << 0,
        ShaderImageAccess = 1 << 1,
        TextureFetch      = 1 << 2,
        Uniform           = 1 << 3,
        BufferUpdate      = 1 << 4,
        Framebuffer       = 1 << 5,
        VertexAttrib      = 1 << 6,
        ElementArray      = 1 << 7,
        Command           = 1 << 8,
        All               = 0xFFFF
    };

    constexpr MemoryBarrier operator|(MemoryBarrier a, MemoryBarrier b) noexcept {
        return static_cast<MemoryBarrier>(static_cast<uint16_t>(a) | static_cast<uint16_t>(b));
    }

    constexpr bool has_flag(MemoryBarrier value, MemoryBarrier flag) noexcept {
        return (static_cast<uint16_t>(value) & static_cast<uint16_t>(flag)) != 0;
    }

    struct GPUCapabilities {
        float max_anisotropy = 1.0f;
        int32_t max_samples = 1;
        int32_t max_texture_units = 16;
        int32_t max_color_attachments = 8;
        int32_t max_ubo_bindings = 36;
        int32_t max_ssbo_bindings = 8;
        int32_t ubo_offset_alignment = 256;
        int32_t max_compute_work_group_invocs = 1024;
    };

    struct RenderState {
        bool depth_test = true;
        bool depth_write = true;
        DepthFunc depth_func = DepthFunc::Less;
        BlendMode blend_mode = BlendMode::None;
        CullMode cull_mode = CullMode::Back;
        FrontFace front_face = FrontFace::CounterClockwise;
        bool wireframe = false;
        bool scissor_test = false;
        bool srgb_framebuffer = false;
        bool color_write = true;
        bool polygon_offset = false;
        float poly_factor = 0.0f;
        float poly_units = 0.0f;
    };

    enum class SkyMode : uint8_t {
        None = 0,
        Procedural,
        Cubemap
    };

    enum class FogMode : uint8_t {
        None = 0,
        Linear,
        Exp2
    };
}