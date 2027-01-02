//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>
#include <array>

#include "render/Frustum.hpp"
#include "render/ShaderData.hpp"

namespace engine {
    class Buffer;
    class Framebuffer;
    class Material;
    class Mesh;
    class RenderContext;
    class Shader;
    class ShaderLibrary;
    class Texture2D;
    class VertexArray;
    struct LightUniformData;
    struct RenderStats;
    struct SceneRenderSettings;
    struct SkySettings;

    struct DrawCommand {
        const Shader* shader{nullptr};
        const Mesh* mesh{nullptr};
        const Material* material{nullptr};
        uint32_t transform_index{0};
        uint32_t submesh_index{0};
        float distance_sq{0.0f};
    };

    struct ShadowDrawCommand {
        const Mesh* mesh{nullptr};
        const Material* material{nullptr};
        uint32_t transform_index{0};
        uint32_t submesh_index{0};
        AABB world_bounds{};
        bool alpha_masked{false};
    };

    struct RenderFrameContext {
        RenderContext& rc;
        const SceneRenderSettings& settings;
        RenderStats& stats;

        // Camera
        const glm::mat4& camera_view;
        const glm::mat4& camera_projection;
        const glm::mat4& camera_view_projection;
        const glm::vec3& camera_position;

        // Lighting & sky
        const LightUniformData& light_data;
        bool directional_cast_shadows{true};
        const std::array<bool, MAX_POINT_LIGHTS>& point_light_cast_shadows;
        const SkySettings& active_sky;

        // Submitted queues
        const std::vector<glm::mat4>& transforms;
        const std::vector<ShadowDrawCommand>& shadow_queue;
        const std::vector<DrawCommand>& opaque_queue;
        const std::vector<DrawCommand>& transparent_queue;

        // Shared GPU resources
        VertexArray& mesh_vao;
        VertexArray& fullscreen_vao;
        const Shader* mesh_shader{nullptr};
        Buffer& material_ubo;
        const Texture2D& white_texture;
        const Texture2D& flat_normal_texture;

        // HDR & output targets
        Framebuffer* hdr_msaa_fbo{nullptr};
        Framebuffer* hdr_fbo{nullptr};
        Framebuffer* hdr_draw_target{nullptr};
        uint32_t hdr_width{0};
        uint32_t hdr_height{0};
        uint32_t hdr_samples{1};

        Framebuffer* output_fbo{nullptr};
        uint32_t output_width{0};
        uint32_t output_height{0};

        // Inter-pass outputs (blackboard)
        const Texture2D* bloom_texture{nullptr};

        // Per-pass bind cache (shared across geometry/shadow passes)
        const Shader* last_bound_shader{nullptr};
        const Material* last_bound_material{nullptr};
        const Mesh* last_bound_mesh{nullptr};

        void reset_bind_cache() noexcept;
        void draw_queue(const std::vector<DrawCommand>& queue);
        void bind_material(const Material& material, const Shader* active_shader = nullptr);
        void bind_mesh(const Mesh& mesh);
    };

    class RenderPass {
    public:
        virtual ~RenderPass() = default;

        virtual void init(RenderContext& context, ShaderLibrary& shaders) = 0;
        virtual void execute(RenderFrameContext& frame) = 0;
        virtual void shutdown() = 0;

        virtual void on_resize(uint32_t width, uint32_t height) {}
        virtual void on_settings_changed(const SceneRenderSettings& settings) {}
    };
}
