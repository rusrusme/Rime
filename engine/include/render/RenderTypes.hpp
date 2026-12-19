//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>

namespace engine {
    enum class TextureFormat : uint8_t {
        None = 0,
        RGBA8,
        RGB8,
        RGBA16F,
        RGBA32F,
        R32_UINT,
        Depth24Stencil8,
        Depth32F
    };
}
