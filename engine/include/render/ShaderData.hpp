//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace engine {
    constexpr uint32_t CAMERA_UBO_BINDING = 0;
    constexpr uint32_t FRAME_UBO_BINDING  = 1;

    struct alignas(16) CameraUniformData {
        glm::mat4 view{1.0f};
        glm::mat4 projection{1.0f};
        glm::mat4 view_projection{1.0f};
        glm::vec4 position{0.0f, 0.0f, 0.0f, 1.0f};
    };

    struct alignas(16) FrameUniformData {
        glm::vec2 viewport_size{0.0f, 0.0f};
        float time{0.0f};
        float delta_time{0.0f};
    };
}