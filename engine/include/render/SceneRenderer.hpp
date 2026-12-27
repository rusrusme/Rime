//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <memory>
#include <vector>
#include <glm/glm.hpp>

#include "render/Buffer.hpp"
#include "render/RenderObject.hpp"
#include "render/ShaderData.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    class Camera;
    class Framebuffer;
    class Mesh;
    class RenderContext;
    class Scene;
    class Shader;
    class ShaderLibrary;
    class Texture2D;
    struct Material;
    struct SystemContext;

    class SceneRenderer {
    public:
        SceneRenderer() = default;
        ~SceneRenderer();

        SceneRenderer(const SceneRenderer&)                = delete;
        SceneRenderer& operator=(const SceneRenderer&)     = delete;
        SceneRenderer(SceneRenderer&&) noexcept            = delete;
        SceneRenderer& operator=(SceneRenderer&&) noexcept = delete;

        void init(RenderContext& render_context, ShaderLibrary& shader_library);
        void shutdown();

        void begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data);
        void end_scene(Framebuffer* target_framebuffer = nullptr,
                       uint32_t default_fb_width       = 0,
                       uint32_t default_fb_height      = 0) const;

        void submit(const RenderObject& object);
        void submit(const Mesh* mesh, const glm::mat4& transform);
        void submit(const Mesh* mesh,
                    const glm::mat4& transform,
                    const Texture2D* albedo_texture,
                    const Texture2D* normal_texture             = nullptr,
                    const Texture2D* metallic_roughness_texture = nullptr,
                    const glm::vec4& albedo_color               = glm::vec4(1.0f),
                    float metallic                              = 0.0f,
                    float roughness                             = 1.0f);

        void render_scene(const std::shared_ptr<Scene>& scene,
                          SystemContext& context,
                          float delta_time,
                          const Camera* override_camera   = nullptr,
                          Framebuffer* target_framebuffer = nullptr);

    private:
        void execute_opaque_pass() const;
        void bind_material(const Shader& shader,
                           const glm::vec4& base_color,
                           float metallic,
                           float roughness,
                           const Texture2D* albedo_map,
                           const Texture2D* normal_map,
                           const Texture2D* metallic_roughness_map) const;

        RenderContext* render_context_{nullptr};
        ShaderLibrary* shader_library_{nullptr};

        std::unique_ptr<Buffer> camera_ubo_;
        std::unique_ptr<Buffer> frame_ubo_;
        std::unique_ptr<VertexArray> mesh_vao_;
        std::shared_ptr<Shader> mesh_shader_;

        std::vector<RenderObject> opaque_queue_;
        float total_time_{0.0f};
    };
}