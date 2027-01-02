//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/SceneRenderer.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

#include "asset/AssetManager.hpp"
#include "core/Assertions.hpp"
#include "core/Instrumentor.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Camera.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/Texture.hpp"
#include "render/pass/BloomPass.hpp"
#include "render/pass/HdrResolvePass.hpp"
#include "render/pass/OpaquePass.hpp"
#include "render/pass/PointShadowPass.hpp"
#include "render/pass/PostProcessPass.hpp"
#include "render/pass/ShadowPass.hpp"
#include "render/pass/SkyPass.hpp"
#include "render/pass/TransparentPass.hpp"
#include "scene/Scene.hpp"
#include "scene/ecs/Entity.hpp"

namespace engine {
    SceneRenderer::~SceneRenderer() {
        shutdown();
    }

    const Framebuffer* SceneRenderer::shadow_framebuffer() const noexcept {
        return shadow_pass_ ? shadow_pass_->framebuffer() : nullptr;
    }

    uint32_t SceneRenderer::point_shadow_map_id() const noexcept {
        return point_shadow_pass_ ? point_shadow_pass_->depth_texture_id() : 0;
    }

    void SceneRenderer::init(RenderContext& render_context, ShaderLibrary& shader_library) {
        render_context_ = &render_context;
        shader_library_ = &shader_library;

        camera_ubo_ = std::make_unique<Buffer>(sizeof(CameraUniformData), nullptr, BufferUsage::Dynamic);
        frame_ubo_ = std::make_unique<Buffer>(sizeof(FrameUniformData), nullptr, BufferUsage::Dynamic);
        material_ubo_ = std::make_unique<Buffer>(sizeof(MaterialUniformData), nullptr, BufferUsage::Dynamic);
        light_ubo_ = std::make_unique<Buffer>(sizeof(LightUniformData), nullptr, BufferUsage::Dynamic);
        environment_ubo_ = std::make_unique<Buffer>(sizeof(EnvironmentUniformData), nullptr, BufferUsage::Dynamic);

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);
        environment_ubo_->bind_uniform(ENVIRONMENT_UBO_BINDING);

        constexpr uint8_t white_px[4] = {255, 255, 255, 255};
        constexpr uint8_t flat_normal_px[4] = {128, 128, 255, 255};
        constexpr uint8_t black_px[4] = {0, 0, 0, 255};
        constexpr TextureSpec fallback_spec{
            .width            = 1,
            .height           = 1,
            .format           = TextureFormat::RGBA8,
            .min_filter       = TextureFilter::Nearest,
            .mag_filter       = TextureFilter::Nearest,
            .wrap_s           = TextureWrap::Repeat,
            .wrap_t           = TextureWrap::Repeat,
            .generate_mipmaps = false,
            .max_anisotropy   = 1.0f
        };
        white_texture_ = std::make_unique<Texture2D>(fallback_spec, white_px, sizeof(white_px));
        flat_normal_texture_ = std::make_unique<Texture2D>(fallback_spec, flat_normal_px, sizeof(flat_normal_px));

        fallback_cubemap_ = std::make_unique<TextureCube>(TextureCubeSpec{
            .size             = 1,
            .format           = TextureFormat::RGBA8,
            .min_filter       = TextureFilter::Nearest,
            .mag_filter       = TextureFilter::Nearest,
            .generate_mipmaps = false
        });
        for (uint32_t face = 0; face < 6; ++face) {
            fallback_cubemap_->set_face_data(face, black_px, sizeof(black_px));
        }

        mesh_vao_ = std::make_unique<VertexArray>(Vertex::layout());
        fullscreen_vao_ = std::make_unique<VertexArray>(VertexArray::create_empty());

        mesh_shader_ = shader_library_->load("mesh", "engine://shaders/mesh.shader");
        equirect_to_cubemap_shader_ = shader_library_->load("equirect_to_cubemap", "engine://shaders/equirect_to_cubemap.shader");

        // Build ordered render pipeline
        passes_.clear();

        auto shadow_pass = std::make_unique<ShadowPass>();
        shadow_pass_ = shadow_pass.get();

        auto point_shadow_pass = std::make_unique<PointShadowPass>();
        point_shadow_pass_ = point_shadow_pass.get();

        passes_.push_back(std::move(shadow_pass));
        passes_.push_back(std::move(point_shadow_pass));
        passes_.push_back(std::make_unique<OpaquePass>());
        passes_.push_back(std::make_unique<SkyPass>());
        passes_.push_back(std::make_unique<TransparentPass>());
        passes_.push_back(std::make_unique<HdrResolvePass>());
        passes_.push_back(std::make_unique<BloomPass>());
        passes_.push_back(std::make_unique<PostProcessPass>());

        for (auto& pass : passes_) {
            pass->init(*render_context_, *shader_library_);
            pass->on_settings_changed(settings_);
        }

        transforms_.reserve(1024);
        shadow_queue_.reserve(1024);
        opaque_queue_.reserve(1024);
        transparent_queue_.reserve(256);
    }

    void SceneRenderer::shutdown() {
        for (auto it = passes_.rbegin(); it != passes_.rend(); ++it) {
            (*it)->shutdown();
        }
        passes_.clear();
        shadow_pass_ = nullptr;
        point_shadow_pass_ = nullptr;

        shadow_queue_.clear();
        opaque_queue_.clear();
        transparent_queue_.clear();
        transforms_.clear();
        transient_materials_.clear();
        cached_hdri_cubemap_.reset();
        cached_hdri_handle_ = AssetHandle{0};
        cached_hdri_resolution_ = 0;
        active_sky_.cubemap.reset();
        settings_.sky.cubemap.reset();
        equirect_to_cubemap_shader_.reset();
        mesh_shader_.reset();
        fullscreen_vao_.reset();
        mesh_vao_.reset();
        fallback_cubemap_.reset();
        flat_normal_texture_.reset();
        white_texture_.reset();
        hdr_msaa_fbo_.reset();
        hdr_fbo_.reset();
        hdr_width_ = 0;
        hdr_height_ = 0;
        hdr_samples_ = 1;
        environment_ubo_.reset();
        light_ubo_.reset();
        material_ubo_.reset();
        frame_ubo_.reset();
        camera_ubo_.reset();
        shader_library_ = nullptr;
        render_context_ = nullptr;
    }

    void SceneRenderer::set_settings(const SceneRenderSettings& settings) {
        settings_ = settings;
        settings_.shadows.resolution = std::max(settings_.shadows.resolution, 256u);
        settings_.point_shadows.resolution = std::max(settings_.point_shadows.resolution, 128u);

        for (auto& pass : passes_) {
            pass->on_settings_changed(settings_);
        }
    }

    std::shared_ptr<TextureCube> SceneRenderer::create_cubemap_from_equirectangular(
        const Texture2D& equirectangular,
        const uint32_t resolution) const {
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");
        if (!equirectangular.valid() || !equirect_to_cubemap_shader_ || !equirect_to_cubemap_shader_->valid()) {
            CORE_ERROR("[SceneRenderer] Cannot bake cubemap from equirectangular texture");
            return nullptr;
        }

        const uint32_t size = std::max(resolution, 64u);
        auto cubemap = std::make_shared<TextureCube>(TextureCubeSpec{
            .size             = size,
            .format           = TextureFormat::RGBA16F,
            .min_filter       = TextureFilter::Linear,
            .mag_filter       = TextureFilter::Linear,
            .generate_mipmaps = true
        });
        if (!cubemap->valid()) {
            return nullptr;
        }

        ScopedDebugGroup dbg(*render_context_, "Equirectangular to Cubemap");
        equirect_to_cubemap_shader_->bind();
        equirectangular.bind(0);
        cubemap->bind_image(0, ImageAccess::WriteOnly, 0);

        const uint32_t groups = (size + 15u) / 16u;
        render_context_->dispatch_compute(groups, groups, 6);
        render_context_->memory_barrier(MemoryBarrier::ShaderImageAccess | MemoryBarrier::TextureFetch);
        Shader::unbind();

        cubemap->generate_mipmaps();
        return cubemap;
    }

    std::shared_ptr<TextureCube> SceneRenderer::load_hdri_cubemap(
        const std::filesystem::path& filepath,
        const uint32_t resolution) const {
        TextureSpec spec{};
        spec.format = TextureFormat::RGBA16F;
        spec.min_filter = TextureFilter::Linear;
        spec.mag_filter = TextureFilter::Linear;
        spec.wrap_s = TextureWrap::Repeat;
        spec.wrap_t = TextureWrap::ClampToEdge;
        spec.generate_mipmaps = false;

        const Texture2D equirect(filepath, spec, true);
        if (!equirect.valid()) {
            return nullptr;
        }
        return create_cubemap_from_equirectangular(equirect, resolution);
    }

    void SceneRenderer::begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data) {
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");

        stats_ = {};
        transforms_.clear();
        shadow_queue_.clear();
        opaque_queue_.clear();
        transparent_queue_.clear();
        transient_materials_.clear();
        point_light_cast_shadows_.fill(false);

        camera_view_ = camera_data.view;
        camera_projection_ = camera_data.projection;
        camera_view_projection_ = camera_data.view_projection;
        camera_position_ = glm::vec3(camera_data.position);
        frustum_ = Frustum::from_view_projection(camera_data.view_projection);

        // Reset per-frame lights and environment to defaults/settings
        light_data_ = LightUniformData{};
        directional_cast_shadows_ = true;
        active_sky_ = settings_.sky;
        active_fog_ = settings_.fog;

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        camera_ubo_->set_data(&camera_data, sizeof(CameraUniformData), 0);

        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        frame_ubo_->set_data(&frame_data, sizeof(FrameUniformData), 0);

        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);
        environment_ubo_->bind_uniform(ENVIRONMENT_UBO_BINDING);
    }

    void SceneRenderer::set_directional_light(const DirectionalLight& light) {
        const float len = glm::length(light.direction);
        const glm::vec3 dir = len > 1e-6f ? (light.direction / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        light_data_.directional.direction_intensity = glm::vec4(dir, light.intensity);
        light_data_.directional.color_pad = glm::vec4(light.color, 0.0f);
        directional_cast_shadows_ = light.cast_shadows;
    }

    void SceneRenderer::set_ambient_light(const glm::vec3& color, const float intensity) {
        light_data_.ambient_color_intensity = glm::vec4(color, intensity);
    }

    void SceneRenderer::submit_point_light(const PointLight& light) {
        if (light_data_.point_light_count >= MAX_POINT_LIGHTS) {
            return;
        }
        const uint32_t idx = light_data_.point_light_count++;
        light_data_.point_lights[idx] = PointLightGPU{
            .position_radius = glm::vec4(light.position, light.radius),
            .color_intensity = glm::vec4(light.color, light.intensity)
        };
        point_light_cast_shadows_[idx] = light.cast_shadows;
    }

    void SceneRenderer::set_sky(const SkySettings& sky) {
        active_sky_ = sky;
    }

    void SceneRenderer::set_fog(const FogSettings& fog) {
        active_fog_ = fog;
    }

    void SceneRenderer::end_scene(Framebuffer* target_framebuffer,
                                  const uint32_t default_fb_width,
                                  const uint32_t default_fb_height) {
        CORE_ASSERT(render_context_ != nullptr);

        const uint32_t out_width = target_framebuffer ? target_framebuffer->width() : default_fb_width;
        const uint32_t out_height = target_framebuffer ? target_framebuffer->height() : default_fb_height;
        if (out_width == 0 || out_height == 0) {
            return;
        }

        // 1. Frame preparation
        upload_lights();
        upload_environment();
        sort_queues();
        ensure_hdr_targets(out_width, out_height);

        // 2. Build frame context and execute passes in pipeline order
        RenderFrameContext frame{
            .rc                       = *render_context_,
            .settings                 = settings_,
            .stats                    = stats_,
            .camera_view              = camera_view_,
            .camera_projection        = camera_projection_,
            .camera_view_projection   = camera_view_projection_,
            .camera_position          = camera_position_,
            .light_data               = light_data_,
            .directional_cast_shadows = directional_cast_shadows_,
            .point_light_cast_shadows = point_light_cast_shadows_,
            .active_sky               = active_sky_,
            .transforms               = transforms_,
            .shadow_queue             = shadow_queue_,
            .opaque_queue             = opaque_queue_,
            .transparent_queue        = transparent_queue_,
            .mesh_vao                 = *mesh_vao_,
            .fullscreen_vao           = *fullscreen_vao_,
            .mesh_shader              = mesh_shader_.get(),
            .material_ubo             = *material_ubo_,
            .white_texture            = *white_texture_,
            .flat_normal_texture      = *flat_normal_texture_,
            .hdr_msaa_fbo             = hdr_msaa_fbo_.get(),
            .hdr_fbo                  = hdr_fbo_.get(),
            .hdr_draw_target          = (hdr_samples_ > 1 && hdr_msaa_fbo_) ? hdr_msaa_fbo_.get() : hdr_fbo_.get(),
            .hdr_width                = hdr_width_,
            .hdr_height               = hdr_height_,
            .hdr_samples              = hdr_samples_,
            .output_fbo               = target_framebuffer,
            .output_width             = out_width,
            .output_height            = out_height
        };

        for (auto& pass : passes_) {
            pass->execute(frame);
        }
    }

    void SceneRenderer::submit(const RenderObject& object) {
        if (!object.mesh) return;

        static const Material default_material{};

        const Mesh& mesh = *object.mesh;
        const auto& submeshes = mesh.submeshes();
        const auto& materials = mesh.materials();
        const auto xf_index = static_cast<uint32_t>(transforms_.size());
        transforms_.push_back(object.transform);
        ++stats_.submitted_objects;

        for (uint32_t i = 0; i < static_cast<uint32_t>(submeshes.size()); ++i) {
            const Submesh& submesh = submeshes[i];
            if (submesh.index_count == 0) continue;

            ++stats_.submitted_submeshes;

            const bool has_sub_bounds = (submesh.bounds.min != submesh.bounds.max);
            const AABB& local_bounds = has_sub_bounds ? submesh.bounds : mesh.bounds();
            const AABB world_bounds = Frustum::transform_aabb(local_bounds, object.transform);

            const Material* mat = object.material_override
                                  ? object.material_override
                                  : (submesh.material_index < materials.size()
                                     ? &materials[submesh.material_index]
                                     : &default_material);

            if ((settings_.shadows.enabled || settings_.point_shadows.enabled) && mat->alpha_mode != AlphaMode::Blend) {
                shadow_queue_.push_back(ShadowDrawCommand{
                    .mesh            = object.mesh,
                    .material        = mat,
                    .transform_index = xf_index,
                    .submesh_index   = i,
                    .world_bounds    = world_bounds,
                    .alpha_masked    = (mat->alpha_mode == AlphaMode::Mask)
                });
            }

            if (settings_.frustum_culling && !frustum_.intersects_aabb(world_bounds)) {
                ++stats_.culled_submeshes;
                continue;
            }

            const glm::vec3 world_center = (world_bounds.min + world_bounds.max) * 0.5f;
            const glm::vec3 delta = world_center - camera_position_;
            const float dist_sq = glm::dot(delta, delta);

            const Shader* resolved_shader = (mat->shader && mat->shader->valid())
                                            ? mat->shader.get()
                                            : mesh_shader_.get();

            DrawCommand cmd{
                .shader          = resolved_shader,
                .mesh            = object.mesh,
                .material        = mat,
                .transform_index = xf_index,
                .submesh_index   = i,
                .distance_sq     = dist_sq
            };

            if (mat->alpha_mode == AlphaMode::Blend) {
                transparent_queue_.push_back(cmd);
            }
            else {
                opaque_queue_.push_back(cmd);
            }
        }
    }

    void SceneRenderer::submit(const Mesh* mesh, const glm::mat4& transform, const Material* material_override) {
        submit(RenderObject{
            .mesh              = mesh,
            .transform         = transform,
            .material_override = material_override
        });
    }

    void SceneRenderer::submit(const Mesh* mesh, const glm::mat4& transform, Material material_override) {
        if (!mesh) return;
        const Material& stored = transient_materials_.emplace_back(std::move(material_override));
        submit(RenderObject{
            .mesh              = mesh,
            .transform         = transform,
            .material_override = &stored
        });
    }

    void SceneRenderer::render_scene(const std::shared_ptr<Scene>& scene,
                                     SystemContext& context,
                                     const float delta_time,
                                     const Camera* override_camera,
                                     Framebuffer* target_framebuffer) {
        PROFILE_FUNCTION();
        if (!scene) return;
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");

        ScopedDebugGroup debug_group(*render_context_, "Scene Render");

        const uint32_t fb_width = target_framebuffer ? target_framebuffer->spec().width : context.window.width();
        const uint32_t fb_height = target_framebuffer ? target_framebuffer->spec().height : context.window.height();
        if (fb_width == 0 || fb_height == 0) return;

        total_time_ += delta_time;

        FrameUniformData frame_data{
            .viewport_size = {static_cast<float>(fb_width), static_cast<float>(fb_height)},
            .time          = total_time_,
            .delta_time    = delta_time
        };

        CameraUniformData camera_data{};
        if (override_camera) {
            camera_data.view = override_camera->view();
            camera_data.projection = override_camera->projection();
            camera_data.view_projection = override_camera->view_projection();
            camera_data.position = glm::vec4(override_camera->position(), 1.0f);
        }
        else {
            auto found_camera = false;
            const float aspect_ratio = static_cast<float>(fb_width) / static_cast<float>(fb_height);

            auto camera_view = scene->view<TransformComponent, CameraComponent>(exclude<DisabledComponent>);
            for (const auto& [entity_handle, transform, camera_comp] : camera_view.each()) {
                if (!camera_comp.is_primary) continue;

                camera_comp.set_aspect_ratio(aspect_ratio);
                camera_comp.update_matrices(transform);

                camera_data.view = camera_comp.view();
                camera_data.projection = camera_comp.projection();
                camera_data.view_projection = camera_comp.view_projection();
                camera_data.position = glm::vec4(transform.position, 1.0f);

                found_camera = true;
                break;
            }

            if (!found_camera) {
                clear_output_target(target_framebuffer, fb_width, fb_height);
                return;
            }
        }

        begin_scene(camera_data, frame_data);

        // Optional ECS SkyComponent overrides settings_.sky / settings_.fog for this frame
        const auto sky_view = scene->view<SkyComponent>(exclude<DisabledComponent>);
        for (const auto& [entity_handle, sky_comp] : sky_view.each()) {
            std::shared_ptr<TextureCube> cubemap;
            if (sky_comp.mode == SkyMode::Cubemap && sky_comp.hdri_handle != 0) {
                const uint32_t res = std::max(sky_comp.cubemap_resolution, 64u);
                if (cached_hdri_handle_ != sky_comp.hdri_handle ||
                    cached_hdri_resolution_ != res ||
                    !cached_hdri_cubemap_) {
                    if (const auto equirect = context.assets.get<Texture2D>(sky_comp.hdri_handle)) {
                        cached_hdri_cubemap_ = create_cubemap_from_equirectangular(*equirect, res);
                        cached_hdri_handle_ = sky_comp.hdri_handle;
                        cached_hdri_resolution_ = res;
                    }
                }
                cubemap = cached_hdri_cubemap_;
            }

            set_sky(SkySettings{
                .mode               = sky_comp.mode,
                .cubemap            = std::move(cubemap),
                .zenith_color       = sky_comp.zenith_color,
                .horizon_color      = sky_comp.horizon_color,
                .ground_color       = sky_comp.ground_color,
                .horizon_falloff    = sky_comp.horizon_falloff,
                .intensity          = sky_comp.intensity,
                .ibl_intensity      = sky_comp.ibl_intensity,
                .sun_disk_size      = sky_comp.sun_disk_size,
                .sun_disk_intensity = sky_comp.sun_disk_intensity
            });

            set_fog(FogSettings{
                .mode      = sky_comp.fog_mode,
                .color     = sky_comp.fog_color,
                .density   = sky_comp.fog_density,
                .start     = sky_comp.fog_start,
                .end       = sky_comp.fog_end,
                .match_sky = sky_comp.fog_match_sky
            });
            break;
        }

        const auto all_dir_lights = scene->view<DirectionalLightComponent>();
        if (!all_dir_lights.empty()) {
            bool found_active_dir = false;
            const auto active_dir_view = scene->view<TransformComponent, DirectionalLightComponent>(exclude<DisabledComponent>);
            for (const auto& [entity_handle, transform, dir_light] : active_dir_view.each()) {
                set_directional_light(DirectionalLight{
                    .direction    = -transform.get_forward(),
                    .color        = dir_light.color,
                    .intensity    = dir_light.intensity,
                    .cast_shadows = dir_light.cast_shadows
                });
                found_active_dir = true;
                break;
            }
            if (!found_active_dir) {
                set_directional_light(DirectionalLight{
                    .direction    = {0.0f, 1.0f, 0.0f},
                    .color        = {0.0f, 0.0f, 0.0f},
                    .intensity    = 0.0f,
                    .cast_shadows = false
                });
            }
        }

        const auto point_light_view = scene->view<TransformComponent, PointLightComponent>(exclude<DisabledComponent>);
        for (const auto& [entity_handle, transform, point_light] : point_light_view.each()) {
            submit_point_light(PointLight{
                .position     = transform.position,
                .color        = point_light.color,
                .intensity    = point_light.intensity,
                .radius       = point_light.radius,
                .cast_shadows = point_light.cast_shadows
            });
        }

        const auto mesh_view = scene->view<TransformComponent, MeshComponent>(exclude<DisabledComponent>);
        for (const auto& [entity_handle, transform, mesh_comp] : mesh_view.each()) {
            const std::shared_ptr<Mesh> mesh_asset = context.assets.get<Mesh>(mesh_comp.handle);
            if (!mesh_asset) continue;

            const Material* mat_override = nullptr;
            Entity entity{entity_handle, scene.get()};
            if (entity.has_component<MaterialComponent>()) {
                const auto& mat_comp = entity.get_component<MaterialComponent>();
                if (const auto mat_asset = context.assets.get<Material>(mat_comp.handle)) {
                    mat_override = mat_asset.get();
                }
            }
            submit(mesh_asset.get(), transform.get_matrix(), mat_override);
        }

        end_scene(target_framebuffer, fb_width, fb_height);
    }

    // -------------------------------------------------------------------------
    // Frame preparation & target lifecycle
    // -------------------------------------------------------------------------

    void SceneRenderer::upload_lights() {
        stats_.point_light_count = light_data_.point_light_count;
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);
        light_ubo_->set_data(&light_data_, sizeof(LightUniformData), 0);
    }

    void SceneRenderer::upload_environment() {
        SkyMode effective_mode = active_sky_.mode;
        if (effective_mode == SkyMode::Cubemap && (!active_sky_.cubemap || !active_sky_.cubemap->valid())) {
            effective_mode = SkyMode::Procedural;
        }

        const TextureCube& cube = (effective_mode == SkyMode::Cubemap && active_sky_.cubemap)
                                  ? *active_sky_.cubemap
                                  : *fallback_cubemap_;
        cube.bind(SKY_CUBEMAP_SLOT);

        const float max_lod = static_cast<float>(std::max(cube.mip_levels(), 1u) - 1u);
        const float sun_rad = glm::radians(std::clamp(active_sky_.sun_disk_size, 0.05f, 15.0f));
        const float sun_disk_cos = std::cos(sun_rad);

        env_data_ = EnvironmentUniformData{
            .sky_zenith_intensity = glm::vec4(active_sky_.zenith_color, std::max(active_sky_.intensity, 0.0f)),
            .sky_horizon_falloff  = glm::vec4(active_sky_.horizon_color, std::clamp(active_sky_.horizon_falloff, 0.0f, 1.0f)),
            .sky_ground_max_lod   = glm::vec4(active_sky_.ground_color, max_lod),
            .sky_params           = glm::vec4(
                static_cast<float>(effective_mode),
                sun_disk_cos,
                std::max(active_sky_.sun_disk_intensity, 0.0f),
                std::max(active_sky_.ibl_intensity, 0.0f)
            ),
            .fog_color_density = glm::vec4(active_fog_.color, std::max(active_fog_.density, 0.0f)),
            .fog_params        = glm::vec4(
                static_cast<float>(active_fog_.mode),
                active_fog_.start,
                std::max(active_fog_.end, active_fog_.start + 1e-3f),
                active_fog_.match_sky ? 1.0f : 0.0f
            )
        };

        environment_ubo_->bind_uniform(ENVIRONMENT_UBO_BINDING);
        environment_ubo_->set_data(&env_data_, sizeof(EnvironmentUniformData), 0);
    }

    void SceneRenderer::sort_queues() {
        std::ranges::sort(shadow_queue_, [](const ShadowDrawCommand& a, const ShadowDrawCommand& b) {
            if (a.alpha_masked != b.alpha_masked) return !a.alpha_masked;
            if (a.alpha_masked && a.material != b.material) return a.material < b.material;
            return a.mesh < b.mesh;
        });

        std::ranges::sort(opaque_queue_, [](const DrawCommand& a, const DrawCommand& b) {
            if (a.shader != b.shader) return a.shader < b.shader;
            if (a.material != b.material) return a.material < b.material;
            if (a.mesh != b.mesh) return a.mesh < b.mesh;
            return a.distance_sq < b.distance_sq;
        });

        std::ranges::sort(transparent_queue_, [](const DrawCommand& a, const DrawCommand& b) {
            return a.distance_sq > b.distance_sq;
        });

        stats_.opaque_draws = static_cast<uint32_t>(opaque_queue_.size());
        stats_.transparent_draws = static_cast<uint32_t>(transparent_queue_.size());
    }

    void SceneRenderer::ensure_hdr_targets(const uint32_t width, const uint32_t height) {
        const auto max_samples = static_cast<uint32_t>(std::max(render_context_->capabilities().max_samples, 1));
        uint32_t samples = std::clamp(settings_.post_process.msaa_samples, 1u, max_samples);
        samples = std::bit_floor(samples);

        const bool size_changed = (hdr_width_ != width || hdr_height_ != height);
        const bool samples_changed = (hdr_samples_ != samples);

        if (!hdr_fbo_ || size_changed || samples_changed) {
            hdr_width_ = width;
            hdr_height_ = height;
            hdr_samples_ = samples;

            if (samples > 1) {
                hdr_msaa_fbo_ = std::make_unique<Framebuffer>(FramebufferSpec{
                    .width       = width,
                    .height      = height,
                    .samples     = samples,
                    .attachments = {TextureFormat::RGBA16F, TextureFormat::Depth24Stencil8}
                });
                hdr_fbo_ = std::make_unique<Framebuffer>(FramebufferSpec{
                    .width       = width,
                    .height      = height,
                    .samples     = 1,
                    .attachments = {TextureFormat::RGBA16F}
                });
            }
            else {
                hdr_msaa_fbo_.reset();
                hdr_fbo_ = std::make_unique<Framebuffer>(FramebufferSpec{
                    .width       = width,
                    .height      = height,
                    .samples     = 1,
                    .attachments = {TextureFormat::RGBA16F, TextureFormat::Depth24Stencil8}
                });
            }

            if (size_changed) {
                for (auto& pass : passes_) {
                    pass->on_resize(width, height);
                }
            }
        }
    }

    void SceneRenderer::clear_output_target(Framebuffer* target_framebuffer,
                                            const uint32_t default_fb_width,
                                            const uint32_t default_fb_height) {
        const auto& cc = settings_.clear_color;
        if (target_framebuffer) {
            target_framebuffer->bind();
            target_framebuffer->clear_color(0, cc.r, cc.g, cc.b, cc.a);
            if (target_framebuffer->has_depth_attachment()) {
                target_framebuffer->clear_depth(1.0f);
            }
            Framebuffer::unbind();
        }
        else {
            render_context_->bind_default_framebuffer();
            render_context_->set_viewport(default_fb_width, default_fb_height);
            render_context_->clear(cc.r, cc.g, cc.b, cc.a, ClearFlags::ColorDepth);
        }
    }
}
