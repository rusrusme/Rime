//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/SceneRenderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <glm/gtc/matrix_transform.hpp>

#include "asset/AssetManager.hpp"
#include "core/Assertions.hpp"
#include "core/Instrumentor.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Camera.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/Texture.hpp"
#include "scene/Scene.hpp"
#include "scene/ecs/Entity.hpp"

namespace engine {
    SceneRenderer::~SceneRenderer() {
        shutdown();
    }

    void SceneRenderer::init(RenderContext& render_context, ShaderLibrary& shader_library) {
        render_context_ = &render_context;
        shader_library_ = &shader_library;

        camera_ubo_ = std::make_unique<Buffer>(sizeof(CameraUniformData), nullptr, BufferUsage::Dynamic);
        frame_ubo_ = std::make_unique<Buffer>(sizeof(FrameUniformData), nullptr, BufferUsage::Dynamic);
        material_ubo_ = std::make_unique<Buffer>(sizeof(MaterialUniformData), nullptr, BufferUsage::Dynamic);
        light_ubo_ = std::make_unique<Buffer>(sizeof(LightUniformData), nullptr, BufferUsage::Dynamic);
        shadow_ubo_ = std::make_unique<Buffer>(sizeof(ShadowUniformData), nullptr, BufferUsage::Dynamic);

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);
        shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);

        const uint32_t shadow_res = std::max(settings_.shadows.resolution, 256u);
        shadow_fbo_ = std::make_unique<Framebuffer>(FramebufferSpec{
            .width         = shadow_res,
            .height        = shadow_res,
            .layers        = SHADOW_CASCADE_COUNT,
            .samples       = 1,
            .depth_compare = true,
            .attachments   = {TextureFormat::Depth32F}
        });

        constexpr uint8_t white_px[4] = {255, 255, 255, 255};
        constexpr uint8_t flat_normal_px[4] = {128, 128, 255, 255};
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

        mesh_vao_ = std::make_unique<VertexArray>(Vertex::layout());

        mesh_shader_ = shader_library_->load("mesh", "engine://shaders/mesh.shader");
        shadow_opaque_shader_ = shader_library_->load("shadow_opaque", "engine://shaders/shadow.shader");
        shadow_masked_shader_ = shader_library_->load("shadow_masked", "engine://shaders/shadow.shader", {
                                                          {.name = "ALPHA_TEST", .value = ""}
                                                      });

        transforms_.reserve(1024);
        shadow_queue_.reserve(1024);
        opaque_queue_.reserve(1024);
        transparent_queue_.reserve(256);
    }

    void SceneRenderer::shutdown() {
        shadow_queue_.clear();
        opaque_queue_.clear();
        transparent_queue_.clear();
        transforms_.clear();
        transient_materials_.clear();
        last_bound_material_ = nullptr;
        last_bound_mesh_ = nullptr;
        shadow_masked_shader_.reset();
        shadow_opaque_shader_.reset();
        mesh_shader_.reset();
        mesh_vao_.reset();
        flat_normal_texture_.reset();
        white_texture_.reset();
        shadow_fbo_.reset();
        shadow_ubo_.reset();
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

        if (shadow_fbo_ && shadow_fbo_->width() != settings_.shadows.resolution) {
            shadow_fbo_->resize(settings_.shadows.resolution, settings_.shadows.resolution);
        }
    }

    void SceneRenderer::begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data) {
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");

        stats_ = {};
        transforms_.clear();
        shadow_queue_.clear();
        opaque_queue_.clear();
        transparent_queue_.clear();
        transient_materials_.clear();
        last_bound_material_ = nullptr;
        last_bound_mesh_ = nullptr;

        camera_view_ = camera_data.view;
        camera_projection_ = camera_data.projection;
        camera_view_projection_ = camera_data.view_projection;
        camera_position_ = glm::vec3(camera_data.position);
        frustum_ = Frustum::from_view_projection(camera_data.view_projection);

        // Reset lights to defaults each frame (callers can override via set_* / submit_point_light)
        light_data_ = LightUniformData{};
        directional_cast_shadows_ = true;

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        camera_ubo_->set_data(&camera_data, sizeof(CameraUniformData), 0);

        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        frame_ubo_->set_data(&frame_data, sizeof(FrameUniformData), 0);

        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);
        shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);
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
        light_data_.point_lights[light_data_.point_light_count++] = PointLightGPU{
            .position_radius = glm::vec4(light.position, light.radius),
            .color_intensity = glm::vec4(light.color, light.intensity)
        };
    }

    void SceneRenderer::end_scene(Framebuffer* target_framebuffer,
                                  const uint32_t default_fb_width,
                                  const uint32_t default_fb_height) {
        CORE_ASSERT(render_context_ != nullptr);

        // 1. Frame preparation
        upload_lights();
        sort_queues();

        // 2. Offscreen shadow pre-pass
        render_shadow_pass();

        // 3. Main render target passes
        begin_render_target(target_framebuffer, default_fb_width, default_fb_height);
        render_opaque_pass();
        render_transparent_pass();
        end_render_target(target_framebuffer);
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

            // Queue shadow casters BEFORE camera frustum culling so off-camera geometry still casts shadows
            if (settings_.shadows.enabled && mat->alpha_mode != AlphaMode::Blend) {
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

            DrawCommand cmd{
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
                begin_render_target(target_framebuffer, fb_width, fb_height);
                end_render_target(target_framebuffer);
                return;
            }
        }

        begin_scene(camera_data, frame_data);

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
                .position  = transform.position,
                .color     = point_light.color,
                .intensity = point_light.intensity,
                .radius    = point_light.radius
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

    void SceneRenderer::compute_shadow_cascades() {
        // Extract near/far clip planes from standard right-handed OpenGL perspective projection
        const float p22 = camera_projection_[2][2];
        const float p32 = camera_projection_[3][2];
        float cam_near = 0.1f;
        float cam_far = 1000.0f;

        if (std::abs(p22 - 1.0f) > 1e-5f && std::abs(p22 + 1.0f) > 1e-5f) {
            const float n = p32 / (p22 - 1.0f);
            const float f = p32 / (p22 + 1.0f);
            if (n > 0.0f && f > n) {
                cam_near = n;
                cam_far = f;
            }
        }

        const float shadow_far = std::max(std::min(cam_far, settings_.shadows.max_distance), cam_near + 1.0f);
        const float lambda = std::clamp(settings_.shadows.split_lambda, 0.0f, 1.0f);

        // Practical split scheme (blend between uniform and logarithmic)
        std::array<float, SHADOW_CASCADE_COUNT> splits{};
        for (uint32_t i = 0; i < SHADOW_CASCADE_COUNT; ++i) {
            const float p = static_cast<float>(i + 1) / static_cast<float>(SHADOW_CASCADE_COUNT);
            const float log_s = cam_near * std::pow(shadow_far / cam_near, p);
            const float uni_s = cam_near + (shadow_far - cam_near) * p;
            splits[i] = uni_s + (log_s - uni_s) * lambda;
            shadow_data_.cascade_splits[static_cast<int>(i)] = splits[i];
        }

        // Unproject the 8 NDC corners of the full camera frustum into world space
        const glm::mat4 inv_vp = glm::inverse(camera_view_projection_);
        std::array<glm::vec3, 4> near_corners{};
        std::array<glm::vec3, 4> far_corners{};

        constexpr std::array<glm::vec2, 4> ndc_xy = {
            {
                {-1.0f, -1.0f},
                {1.0f, -1.0f},
                {1.0f, 1.0f},
                {-1.0f, 1.0f},
            }
        };

        for (size_t i = 0; i < 4; ++i) {
            glm::vec4 n_pt = inv_vp * glm::vec4(ndc_xy[i], -1.0f, 1.0f);
            glm::vec4 f_pt = inv_vp * glm::vec4(ndc_xy[i], 1.0f, 1.0f);
            near_corners[i] = glm::vec3(n_pt) / n_pt.w;
            far_corners[i] = glm::vec3(f_pt) / f_pt.w;
        }

        // Fixed light-view orientation (depends only on light direction -> zero rotational drift)
        const glm::vec3 light_dir = glm::normalize(glm::vec3(light_data_.directional.direction_intensity));
        const glm::vec3 up = (std::abs(light_dir.y) > 0.99f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::mat4 light_view = glm::lookAt(glm::vec3(0.0f), -light_dir, up);

        const float inv_cam_range = 1.0f / std::max(cam_far - cam_near, 1e-4f);
        const auto resolution = static_cast<float>(shadow_fbo_->width());

        float prev_split = cam_near;
        for (uint32_t c = 0; c < SHADOW_CASCADE_COUNT; ++c) {
            const float t0 = (prev_split - cam_near) * inv_cam_range;
            const float t1 = (splits[c] - cam_near) * inv_cam_range;

            std::array<glm::vec3, 8> slice_corners{};
            glm::vec3 center{0.0f};
            for (size_t i = 0; i < 4; ++i) {
                slice_corners[i] = glm::mix(near_corners[i], far_corners[i], t0);
                slice_corners[i + 4] = glm::mix(near_corners[i], far_corners[i], t1);
                center += slice_corners[i] + slice_corners[i + 4];
            }
            center *= 0.125f;

            // Rotationally invariant bounding sphere prevents shadow swimming during camera turns
            float radius = 0.0f;
            for (const glm::vec3& corner : slice_corners) {
                radius = std::max(radius, glm::length(corner - center));
            }
            radius = std::ceil(radius * 16.0f) / 16.0f;

            const float texel_size = (2.0f * radius) / resolution;
            shadow_data_.cascade_texel_sizes[static_cast<int>(c)] = texel_size;

            // Snap cascade center in light-view space to integer texel increments
            glm::vec3 ls_center = glm::vec3(light_view * glm::vec4(center, 1.0f));
            ls_center.x = std::floor(ls_center.x / texel_size) * texel_size;
            ls_center.y = std::floor(ls_center.y / texel_size) * texel_size;

            // Extend closer-to-light Z boundary so tall off-screen casters (mountains/towers) stay inside
            const float z_pad = std::max(radius * 2.0f, settings_.shadows.caster_padding);
            const float max_ls_z = ls_center.z + radius + z_pad;
            const float min_ls_z = ls_center.z - radius;

            const glm::mat4 light_proj = glm::ortho(
                ls_center.x - radius, ls_center.x + radius,
                ls_center.y - radius, ls_center.y + radius,
                -max_ls_z, -min_ls_z
            );

            shadow_data_.light_space_matrices[c] = light_proj * light_view;
            prev_split = splits[c];
        }

        shadow_data_.shadow_params = glm::vec4(
            settings_.shadows.depth_bias,
            settings_.shadows.normal_bias,
            1.0f,
            settings_.shadows.debug_cascades ? 1.0f : 0.0f
        );
    }

    void SceneRenderer::sort_queues() {
        // Group shadow casters: opaque first (sorted by mesh), then alpha-masked (sorted by material, mesh)
        std::ranges::sort(shadow_queue_, [](const ShadowDrawCommand& a, const ShadowDrawCommand& b) {
            if (a.alpha_masked != b.alpha_masked) return !a.alpha_masked;
            if (a.alpha_masked && a.material != b.material) return a.material < b.material;
            return a.mesh < b.mesh;
        });

        // Minimize material switches -> mesh switches -> front-to-back early-Z
        std::ranges::sort(opaque_queue_, [](const DrawCommand& a, const DrawCommand& b) {
            if (a.material != b.material) return a.material < b.material;
            if (a.mesh != b.mesh) return a.mesh < b.mesh;
            return a.distance_sq < b.distance_sq;
        });

        // Strict back-to-front ordering for alpha blending
        std::ranges::sort(transparent_queue_, [](const DrawCommand& a, const DrawCommand& b) {
            return a.distance_sq > b.distance_sq;
        });

        stats_.opaque_draws = static_cast<uint32_t>(opaque_queue_.size());
        stats_.transparent_draws = static_cast<uint32_t>(transparent_queue_.size());
    }

    void SceneRenderer::begin_render_target(Framebuffer* target_framebuffer,
                                            const uint32_t default_fb_width,
                                            const uint32_t default_fb_height) {
        const auto& cc = settings_.clear_color;
        if (target_framebuffer) {
            target_framebuffer->bind();
            target_framebuffer->clear_color(0, cc.r, cc.g, cc.b, cc.a);
            target_framebuffer->clear_depth(1.0f);
        }
        else {
            render_context_->bind_default_framebuffer();
            render_context_->set_viewport(default_fb_width, default_fb_height);
            render_context_->clear(cc.r, cc.g, cc.b, cc.a, ClearFlags::ColorDepth);
        }
    }

    void SceneRenderer::end_render_target(Framebuffer* target_framebuffer) {
        render_context_->set_depth_write(true);
        if (settings_.wireframe) {
            render_context_->set_wireframe(false);
        }

        if (target_framebuffer) {
            Framebuffer::unbind();
        }
    }

    // -------------------------------------------------------------------------
    // Render passes
    // -------------------------------------------------------------------------

    void SceneRenderer::render_shadow_pass() {
        const bool active = settings_.shadows.enabled &&
                directional_cast_shadows_ &&
                light_data_.directional.direction_intensity.w > 0.0f &&
                shadow_fbo_ && shadow_fbo_->valid() &&
                shadow_opaque_shader_ && shadow_opaque_shader_->valid() &&
                !shadow_queue_.empty();

        if (!active) {
            shadow_data_.shadow_params = glm::vec4(0.0f);
            shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);
            shadow_ubo_->set_data(&shadow_data_, sizeof(ShadowUniformData), 0);
            if (shadow_fbo_ && shadow_fbo_->has_depth_attachment()) {
                shadow_fbo_->depth_attachment().bind(SHADOW_MAP_SLOT);
            }
            return;
        }

        ScopedDebugGroup debug_group(*render_context_, "CSM Shadow Pass");

        compute_shadow_cascades();
        shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);
        shadow_ubo_->set_data(&shadow_data_, sizeof(ShadowUniformData), 0);

        // Keep back-face culling (not front-face) so open terrain meshes still cast shadows;
        // polygon_offset + shader normal bias handle shadow acne cleanly.
        render_context_->apply_state(RenderState{
            .depth_test     = true,
            .depth_write    = true,
            .depth_func     = DepthFunc::Less,
            .blend_mode     = BlendMode::None,
            .cull_mode      = CullMode::Back,
            .color_write    = false,
            .polygon_offset = true,
            .poly_factor    = 1.5f,
            .poly_units     = 2.0f
        });

        mesh_vao_->bind();

        for (uint32_t c = 0; c < SHADOW_CASCADE_COUNT; ++c) {
            shadow_fbo_->bind_layer(c);
            shadow_fbo_->clear_depth(1.0f);

            const glm::mat4& light_vp = shadow_data_.light_space_matrices[c];
            const Frustum cascade_frustum = Frustum::from_view_projection(light_vp);

            last_bound_mesh_ = nullptr;
            last_bound_material_ = nullptr;
            const Shader* active_shader = nullptr;

            for (const ShadowDrawCommand& cmd : shadow_queue_) {
                if (!cascade_frustum.intersects_aabb(cmd.world_bounds)) {
                    continue;
                }

                const Shader* target_shader = cmd.alpha_masked ? shadow_masked_shader_.get() : shadow_opaque_shader_.get();
                if (!target_shader || !target_shader->valid()) {
                    continue;
                }

                if (active_shader != target_shader) {
                    active_shader = target_shader;
                    active_shader->bind();
                    active_shader->set_mat4("u_LightSpaceMatrix", light_vp);
                }

                bind_mesh(*cmd.mesh);
                if (cmd.alpha_masked) {
                    bind_material(*cmd.material);
                }

                render_context_->set_cull_mode(cmd.material->double_sided ? CullMode::None : CullMode::Back);
                active_shader->set_mat4("u_Model", transforms_[cmd.transform_index]);

                const Submesh& submesh = cmd.mesh->submeshes()[cmd.submesh_index];
                render_context_->draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);

                ++stats_.shadow_draws;
                ++stats_.draw_calls;
                stats_.triangle_count += submesh.index_count / 3;
            }
        }

        Shader::unbind();
        Framebuffer::unbind();
        render_context_->set_color_write(true);
        render_context_->set_polygon_offset(false);

        // Bind cascaded shadow map array for opaque & transparent passes
        shadow_fbo_->depth_attachment().bind(SHADOW_MAP_SLOT);
    }

    void SceneRenderer::render_opaque_pass() {
        if (!mesh_shader_ || !mesh_shader_->valid() || opaque_queue_.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(*render_context_, "Opaque Pass");
        render_context_->apply_state(RenderState{
            .depth_test  = true,
            .depth_write = true,
            .depth_func  = DepthFunc::Less,
            .blend_mode  = BlendMode::None,
            .wireframe   = settings_.wireframe
        });

        mesh_shader_->bind();
        mesh_vao_->bind();
        draw_queue(opaque_queue_, *mesh_shader_);
        Shader::unbind();
    }

    void SceneRenderer::render_transparent_pass() {
        if (!mesh_shader_ || !mesh_shader_->valid() || transparent_queue_.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(*render_context_, "Transparent Pass");
        render_context_->apply_state(RenderState{
            .depth_test  = true,
            .depth_write = false,
            .depth_func  = DepthFunc::Less,
            .blend_mode  = BlendMode::Alpha,
            .wireframe   = settings_.wireframe
        });

        mesh_shader_->bind();
        mesh_vao_->bind();
        draw_queue(transparent_queue_, *mesh_shader_);
        Shader::unbind();
    }

    // -------------------------------------------------------------------------
    // Low-level draw helpers
    // -------------------------------------------------------------------------

    void SceneRenderer::draw_queue(const std::vector<DrawCommand>& queue, const Shader& shader) {
        last_bound_material_ = nullptr;
        last_bound_mesh_ = nullptr;

        for (const DrawCommand& cmd : queue) {
            bind_mesh(*cmd.mesh);
            bind_material(*cmd.material);

            render_context_->set_cull_mode(cmd.material->double_sided ? CullMode::None : CullMode::Back);
            shader.set_mat4("u_Model", transforms_[cmd.transform_index]);

            const Submesh& submesh = cmd.mesh->submeshes()[cmd.submesh_index];
            render_context_->draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);

            ++stats_.draw_calls;
            stats_.triangle_count += submesh.index_count / 3;
        }
    }

    void SceneRenderer::bind_material(const Material& material) {
        if (last_bound_material_ == &material) {
            return;
        }
        last_bound_material_ = &material;
        ++stats_.material_binds;

        const MaterialUniformData data = material.to_uniform_data();
        material_ubo_->set_data(&data, sizeof(MaterialUniformData), 0);

        const Texture2D& albedo = material.albedo_map ? *material.albedo_map : *white_texture_;
        const Texture2D& normal = material.normal_map ? *material.normal_map : *flat_normal_texture_;
        const Texture2D& mr = material.metallic_roughness_map ? *material.metallic_roughness_map : *white_texture_;
        const Texture2D& ao = material.ao_map ? *material.ao_map : *white_texture_;
        const Texture2D& emiss = material.emissive_map ? *material.emissive_map : *white_texture_;

        albedo.bind(MATERIAL_SLOT_ALBEDO);
        normal.bind(MATERIAL_SLOT_NORMAL);
        mr.bind(MATERIAL_SLOT_METALLIC_ROUGHNESS);
        ao.bind(MATERIAL_SLOT_AO);
        emiss.bind(MATERIAL_SLOT_EMISSIVE);
    }

    void SceneRenderer::bind_mesh(const Mesh& mesh) {
        if (last_bound_mesh_ == &mesh) {
            return;
        }
        last_bound_mesh_ = &mesh;
        ++stats_.mesh_binds;

        mesh_vao_->bind_vertex_buffer(mesh.vertex_buffer());
        mesh_vao_->bind_index_buffer(mesh.index_buffer());
    }
}
