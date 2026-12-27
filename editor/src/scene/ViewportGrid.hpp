//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <memory>
#include <glm/glm.hpp>

#include "core/SystemContext.hpp"
#include "render/Buffer.hpp"
#include "render/Camera.hpp"
#include "render/Framebuffer.hpp"
#include "render/Shader.hpp"
#include "render/VertexArray.hpp"

namespace editor {
    using namespace engine;

    struct alignas(16) GridUniformData {
        glm::mat4 view{1.0f};
        glm::mat4 projection{1.0f};
        glm::mat4 inv_view{1.0f};
        glm::mat4 inv_projection{1.0f};
        glm::vec4 camera_position{0.0f};
        float near_clip{0.1f};
        float far_clip{1000.0f};
        float grid_scale{1.0f};
        float fade_distance{150.0f};
    };

    static_assert(sizeof(GridUniformData) % 16 == 0, "GridUniformData must be 16-byte aligned");

    class ViewportGrid {
    public:
        static constexpr uint32_t kGridUboBinding = 4;

        void init(SystemContext& context);
        void render(SystemContext& context,
                    const Camera& camera,
                    Framebuffer* target_framebuffer = nullptr);

        void set_scale(const float scale) noexcept { scale_ = scale; }
        void set_fade_distance(const float distance) noexcept { fade_distance_ = distance; }
        [[nodiscard]] float scale() const noexcept { return scale_; }
        [[nodiscard]] float fade_distance() const noexcept { return fade_distance_; }

    private:
        std::shared_ptr<Shader> grid_shader_{nullptr};
        Buffer grid_ubo_{};
        VertexArray empty_vao_{};

        float scale_{1.0f};
        float fade_distance_{150.0f};
        bool initialized_{false};
    };
}
