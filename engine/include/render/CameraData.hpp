//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <glm/glm.hpp>

#include "render/Buffer.hpp"
#include "render/Camera.hpp"

namespace engine {
    struct alignas(16) CameraUniformData {
        glm::mat4 view{1.0f};
        glm::mat4 projection{1.0f};
        glm::mat4 view_projection{1.0f};
        glm::vec4 position{0.0f, 0.0f, 0.0f, 1.0f}; // xyz = world position, w = unused
    };

    class CameraUniformBuffer {
    public:
        static constexpr uint32_t DEFAULT_BINDING = 0;

        explicit CameraUniformBuffer(uint32_t binding = DEFAULT_BINDING)
            : buffer_(sizeof(CameraUniformData), nullptr, BufferUsage::Dynamic),
              binding_(binding) {
            buffer_.bind_uniform(binding_);
        }

        void update(const Camera& camera) {
            const CameraUniformData data{
                .view            = camera.view(),
                .projection      = camera.projection(),
                .view_projection = camera.view_projection(),
                .position        = glm::vec4(camera.position(), 1.0f)
            };
            buffer_.set_data(&data, sizeof(CameraUniformData), 0);
        }

        void bind() const {
            buffer_.bind_uniform(binding_);
        }

        [[nodiscard]] uint32_t binding() const noexcept { return binding_; }

    private:
        Buffer buffer_;
        uint32_t binding_;
    };
}
