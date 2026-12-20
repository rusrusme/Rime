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
}
