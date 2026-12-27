//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <deque>
#include <memory>
#include <vector>
#include <glm/glm.hpp>

#include "render/Buffer.hpp"
#include "render/Material.hpp"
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
                       uint32_t default_fb_height      = 0);

        void submit(const RenderObject& object);
        void submit(const Mesh* mesh, const glm::mat4& transform, const Material* material_override = nullptr);
        void submit(const Mesh* mesh, const glm::mat4& transform, Material material_override);

        void render_scene(const std::shared_ptr<Scene>& scene,
                          SystemContext& context,
                          float delta_time,
                          const Camera* override_camera   = nullptr,
                          Framebuffer* target_framebuffer = nullptr);

        [[nodiscard]] const Texture2D& white_texture() const noexcept { return *white_texture_; }
        [[nodiscard]] const Texture2D& flat_normal_texture() const noexcept { return *flat_normal_texture_; }

    private:
        void execute_opaque_pass();
        void bind_material(const Material& material);

        RenderContext* render_context_{nullptr};
        ShaderLibrary* shader_library_{nullptr};

        std::unique_ptr<Buffer> camera_ubo_;
        std::unique_ptr<Buffer> frame_ubo_;
        std::unique_ptr<Buffer> material_ubo_;
        std::unique_ptr<VertexArray> mesh_vao_;
        std::shared_ptr<Shader> mesh_shader_;

        std::unique_ptr<Texture2D> white_texture_;
        std::unique_ptr<Texture2D> flat_normal_texture_;

        std::vector<RenderObject> opaque_queue_;
        std::deque<Material> transient_materials_; // Pointer-stable storage for per-frame overrides
        const Material* last_bound_material_{nullptr};
        float total_time_{0.0f};
    };
}
