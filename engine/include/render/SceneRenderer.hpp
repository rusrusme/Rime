//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <vector>
#include <glm/glm.hpp>

#include "asset/Asset.hpp"
#include "render/Buffer.hpp"
#include "render/Framebuffer.hpp"
#include "render/Frustum.hpp"
#include "render/Material.hpp"
#include "render/RenderObject.hpp"
#include "render/ShaderData.hpp"
#include "render/TextureCube.hpp"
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
        float normal_bias{1.5f};
        float caster_padding{250.0f};
        bool debug_cascades{false};
    };

    enum class ToneMapMode : uint8_t {
        None = 0,
        Reinhard,
        ACES
    };

    struct PostProcessSettings {
        uint32_t msaa_samples{4};
        ToneMapMode tonemap{ToneMapMode::ACES};
        float exposure{1.0f};
        float gamma{2.2f};

        bool bloom_enabled{true};
        float bloom_threshold{1.0f};
        float bloom_soft_knee{0.5f};
        float bloom_intensity{0.25f};
        float bloom_filter_radius{0.004f};
    };

    struct SkySettings {
        SkyMode mode{SkyMode::None};
        std::shared_ptr<TextureCube> cubemap; // Used when mode == SkyMode::Cubemap

        glm::vec3 zenith_color{0.08f, 0.24f, 0.62f};
        glm::vec3 horizon_color{0.48f, 0.66f, 0.88f};
        glm::vec3 ground_color{0.14f, 0.12f, 0.10f};
        float horizon_falloff{0.65f};
        float intensity{1.0f};
        float ibl_intensity{0.8f};
        float sun_disk_size{0.8f};       // Angular radius in degrees
        float sun_disk_intensity{32.0f}; // Linear HDR sun brightness
    };

    struct FogSettings {
        FogMode mode{FogMode::None};
        glm::vec3 color{0.48f, 0.66f, 0.88f};
        float density{0.0006f};
        float start{200.0f};
        float end{1800.0f};
        bool match_sky{true};
    };

    struct SceneRenderSettings {
        glm::vec4 clear_color{0.1f, 0.1f, 0.12f, 1.0f}; // sRGB clear color (converted to linear for HDR)
        bool frustum_culling{true};
        bool wireframe{false};
        ShadowSettings shadows{};
        PostProcessSettings post_process{};
        SkySettings sky{};
        FogSettings fog{};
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

        // Equirectangular HDRI -> mipmapped HDR TextureCube helpers
        [[nodiscard]] std::shared_ptr<TextureCube> create_cubemap_from_equirectangular(
            const Texture2D& equirectangular,
            uint32_t resolution = 1024) const;
        [[nodiscard]] std::shared_ptr<TextureCube> load_hdri_cubemap(
            const std::filesystem::path& filepath,
            uint32_t resolution = 1024) const;

        void begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data);
        void end_scene(Framebuffer* target_framebuffer = nullptr,
                       uint32_t default_fb_width = 0,
                       uint32_t default_fb_height = 0);

        // Lighting & environment submission (valid between begin_scene and end_scene)
        void set_directional_light(const DirectionalLight& light);
        void set_ambient_light(const glm::vec3& color, float intensity);
        void submit_point_light(const PointLight& light);
        void set_sky(const SkySettings& sky);
        void set_fog(const FogSettings& fog);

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
        [[nodiscard]] ShaderLibrary* shader_library() const noexcept { return shader_library_; }

    private:
        static constexpr uint32_t BLOOM_MIP_COUNT = 5;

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

        // Frame preparation & target lifecycle
        void upload_lights();
        void upload_environment();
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
        void render_sky_pass();
        void render_transparent_pass();
        void render_bloom_pass();
        void render_post_process_pass(Framebuffer* target_framebuffer, uint32_t default_fb_width, uint32_t default_fb_height);

        // Low-level draw helpers
        void draw_queue(const std::vector<DrawCommand>& queue);
        void bind_material(const Material& material, const Shader* active_shader = nullptr);
        void bind_mesh(const Mesh& mesh);

        RenderContext* render_context_{nullptr};
        ShaderLibrary* shader_library_{nullptr};

        std::unique_ptr<Buffer> camera_ubo_;
        std::unique_ptr<Buffer> frame_ubo_;
        std::unique_ptr<Buffer> material_ubo_;
        std::unique_ptr<Buffer> light_ubo_;
        std::unique_ptr<Buffer> shadow_ubo_;
        std::unique_ptr<Buffer> environment_ubo_;
        std::unique_ptr<Framebuffer> shadow_fbo_;
        std::unique_ptr<Framebuffer> hdr_msaa_fbo_;
        std::unique_ptr<Framebuffer> hdr_fbo_;
        std::vector<Framebuffer> bloom_mips_;
        std::unique_ptr<VertexArray> mesh_vao_;
        std::unique_ptr<VertexArray> fullscreen_vao_;
        std::shared_ptr<Shader> mesh_shader_;
        std::shared_ptr<Shader> shadow_opaque_shader_;
        std::shared_ptr<Shader> shadow_masked_shader_;
        std::shared_ptr<Shader> sky_shader_;
        std::shared_ptr<Shader> equirect_to_cubemap_shader_;
        std::shared_ptr<Shader> bloom_downsample_shader_;
        std::shared_ptr<Shader> bloom_upsample_shader_;
        std::shared_ptr<Shader> tonemap_shader_;

        std::unique_ptr<Texture2D> white_texture_;
        std::unique_ptr<Texture2D> flat_normal_texture_;
        std::unique_ptr<TextureCube> fallback_cubemap_;

        // Cached ECS SkyComponent HDRI bake
        AssetHandle cached_hdri_handle_{0};
        uint32_t cached_hdri_resolution_{0};
        std::shared_ptr<TextureCube> cached_hdri_cubemap_;

        SceneRenderSettings settings_{};
        SkySettings active_sky_{};
        FogSettings active_fog_{};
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
        EnvironmentUniformData env_data_{};
        bool directional_cast_shadows_{true};

        std::vector<glm::mat4> transforms_;
        std::vector<ShadowDrawCommand> shadow_queue_;
        std::vector<DrawCommand> opaque_queue_;
        std::vector<DrawCommand> transparent_queue_;
        std::deque<Material> transient_materials_;

        const Shader* last_bound_shader_{nullptr};
        const Material* last_bound_material_{nullptr};
        const Mesh* last_bound_mesh_{nullptr};
        float total_time_{0.0f};
    };
}
