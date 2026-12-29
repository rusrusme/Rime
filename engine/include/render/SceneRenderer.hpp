//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string_view>
#include <vector>
#include <glm/glm.hpp>

#include "render/Buffer.hpp"
#include "render/Framebuffer.hpp"
#include "render/Frustum.hpp"
#include "render/Material.hpp"
#include "render/RenderObject.hpp"
#include "render/ShaderData.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    class Camera;
    class Mesh;
    class RenderContext;
    class Scene;
    class Shader;
    class ShaderLibrary;
    class Texture2D;
    struct SystemContext;

    struct DirectionalLight {
        glm::vec3 direction{0.4f, 0.8f, 0.6f}; // Direction toward the light source
        glm::vec3 color{1.0f, 1.0f, 1.0f};
        float intensity{2.5f};
        bool cast_shadows{true};
    };

    struct PointLight {
        glm::vec3 position{0.0f};
        glm::vec3 color{1.0f, 1.0f, 1.0f};
        float intensity{1.0f};
        float radius{10.0f};
    };

    struct ShadowSettings {
        bool enabled{true};
        uint32_t resolution{2048};
        float max_distance{300.0f};
        float split_lambda{0.75f};
        float depth_bias{0.0005f};
        float normal_bias{1.5f};      // World texel multiplier for normal-offset bias
        float caster_padding{250.0f}; // Extra light-space pullback for tall off-screen casters
        bool debug_cascades{false};
    };

    enum class ToneMapMode : uint8_t {
        None = 0, // Clamped linear (for A/B comparison)
        Reinhard,
        ACES
    };

    struct PostProcessSettings {
        uint32_t msaa_samples{4}; // 1 = single-sampled, 2/4/8 = MSAA resolved before bloom & tonemap
        ToneMapMode tonemap{ToneMapMode::ACES};
        float exposure{1.0f};
        float gamma{2.2f};

        bool bloom_enabled{true};
        float bloom_threshold{1.0f};       // Linear brightness threshold
        float bloom_soft_knee{0.5f};       // Soft knee transition in [0, 1]
        float bloom_intensity{0.25f};      // Additive bloom strength
        float bloom_filter_radius{0.004f}; // UV tent-filter radius during upsample
    };

    struct SceneRenderSettings {
        glm::vec4 clear_color{0.1f, 0.1f, 0.12f, 1.0f}; // sRGB clear color (converted to linear for HDR)
        bool frustum_culling{true};
        bool wireframe{false};
        ShadowSettings shadows{};
        PostProcessSettings post_process{};
    };

    struct RenderStats {
        uint32_t submitted_objects{0};
        uint32_t submitted_submeshes{0};
        uint32_t culled_submeshes{0};
        uint32_t shadow_draws{0};
        uint32_t opaque_draws{0};
        uint32_t transparent_draws{0};
        uint32_t draw_calls{0};
        uint32_t triangle_count{0};
        uint32_t material_binds{0};
        uint32_t mesh_binds{0};
        uint32_t point_light_count{0};
    };

    class SceneRenderer {
    public:
        SceneRenderer() = default;
        ~SceneRenderer();

        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;
        SceneRenderer(SceneRenderer&&) noexcept = delete;
        SceneRenderer& operator=(SceneRenderer&&) noexcept = delete;

        void init(RenderContext& render_context, ShaderLibrary& shader_library);
        void shutdown();

        void set_settings(const SceneRenderSettings& settings);
        [[nodiscard]] const SceneRenderSettings& settings() const noexcept { return settings_; }
        [[nodiscard]] const RenderStats& stats() const noexcept { return stats_; }

        void begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data);
        void end_scene(Framebuffer* target_framebuffer = nullptr,
                       uint32_t default_fb_width = 0,
                       uint32_t default_fb_height = 0);

        // Lighting submission (valid between begin_scene and end_scene)
        void set_directional_light(const DirectionalLight& light);
        void set_ambient_light(const glm::vec3& color, float intensity);
        void submit_point_light(const PointLight& light);

        // Geometry submission
        void submit(const RenderObject& object);
        void submit(const Mesh* mesh, const glm::mat4& transform, const Material* material_override = nullptr);
        void submit(const Mesh* mesh, const glm::mat4& transform, Material material_override);

        // ECS convenience adapter (delegates to begin_scene / submit / end_scene)
        void render_scene(const std::shared_ptr<Scene>& scene,
                          SystemContext& context,
                          float delta_time,
                          const Camera* override_camera = nullptr,
                          Framebuffer* target_framebuffer = nullptr);

        [[nodiscard]] const Texture2D& white_texture() const noexcept { return *white_texture_; }
        [[nodiscard]] const Texture2D& flat_normal_texture() const noexcept { return *flat_normal_texture_; }
        [[nodiscard]] const Framebuffer* shadow_framebuffer() const noexcept { return shadow_fbo_.get(); }
        [[nodiscard]] const Framebuffer* hdr_framebuffer() const noexcept { return hdr_fbo_.get(); }

    private:
        static constexpr uint32_t BLOOM_MIP_COUNT = 5;

        struct DrawCommand {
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

        // Frame preparation & target lifecycle
        void upload_lights();
        void compute_shadow_cascades();
        void sort_queues();
        void ensure_hdr_targets(uint32_t width, uint32_t height);
        void ensure_bloom_targets(uint32_t width, uint32_t height);
        void begin_hdr_target();
        void resolve_hdr_target();
        void clear_output_target(Framebuffer* target_framebuffer, uint32_t default_fb_width, uint32_t default_fb_height);

        // Render passes
        void render_shadow_pass();
        void render_opaque_pass();
        void render_transparent_pass();
        void render_bloom_pass();
        void render_post_process_pass(Framebuffer* target_framebuffer, uint32_t default_fb_width, uint32_t default_fb_height);

        // Low-level draw helpers
        void draw_queue(const std::vector<DrawCommand>& queue, const Shader& shader);
        void bind_material(const Material& material);
        void bind_mesh(const Mesh& mesh);

        RenderContext* render_context_{nullptr};
        ShaderLibrary* shader_library_{nullptr};

        std::unique_ptr<Buffer> camera_ubo_;
        std::unique_ptr<Buffer> frame_ubo_;
        std::unique_ptr<Buffer> material_ubo_;
        std::unique_ptr<Buffer> light_ubo_;
        std::unique_ptr<Buffer> shadow_ubo_;
        std::unique_ptr<Framebuffer> shadow_fbo_;
        std::unique_ptr<Framebuffer> hdr_msaa_fbo_;
        std::unique_ptr<Framebuffer> hdr_fbo_;
        std::vector<Framebuffer> bloom_mips_;
        std::unique_ptr<VertexArray> mesh_vao_;
        std::unique_ptr<VertexArray> fullscreen_vao_;
        std::shared_ptr<Shader> mesh_shader_;
        std::shared_ptr<Shader> shadow_opaque_shader_;
        std::shared_ptr<Shader> shadow_masked_shader_;
        std::shared_ptr<Shader> bloom_downsample_shader_;
        std::shared_ptr<Shader> bloom_upsample_shader_;
        std::shared_ptr<Shader> tonemap_shader_;

        std::unique_ptr<Texture2D> white_texture_;
        std::unique_ptr<Texture2D> flat_normal_texture_;

        SceneRenderSettings settings_{};
        RenderStats stats_{};

        uint32_t hdr_width_{0};
        uint32_t hdr_height_{0};
        uint32_t hdr_samples_{1};

        Frustum frustum_{};
        glm::mat4 camera_view_{1.0f};
        glm::mat4 camera_projection_{1.0f};
        glm::mat4 camera_view_projection_{1.0f};
        glm::vec3 camera_position_{0.0f};

        LightUniformData light_data_{};
        ShadowUniformData shadow_data_{};
        bool directional_cast_shadows_{true};

        std::vector<glm::mat4> transforms_;
        std::vector<ShadowDrawCommand> shadow_queue_;
        std::vector<DrawCommand> opaque_queue_;
        std::vector<DrawCommand> transparent_queue_;
        std::deque<Material> transient_materials_;

        const Material* last_bound_material_{nullptr};
        const Mesh* last_bound_mesh_{nullptr};
        float total_time_{0.0f};
    };
}
