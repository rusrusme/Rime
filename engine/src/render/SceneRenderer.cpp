//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/SceneRenderer.hpp"

#include <algorithm>
#include <utility>

#include "asset/AssetManager.hpp"
#include "core/Assertions.hpp"
#include "core/Instrumentor.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Camera.hpp"
#include "render/Framebuffer.hpp"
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

        camera_ubo_   = std::make_unique<Buffer>(sizeof(CameraUniformData), nullptr, BufferUsage::Dynamic);
        frame_ubo_    = std::make_unique<Buffer>(sizeof(FrameUniformData), nullptr, BufferUsage::Dynamic);
        material_ubo_ = std::make_unique<Buffer>(sizeof(MaterialUniformData), nullptr, BufferUsage::Dynamic);
        light_ubo_    = std::make_unique<Buffer>(sizeof(LightUniformData), nullptr, BufferUsage::Dynamic);

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);

        constexpr uint8_t white_px[4]       = {255, 255, 255, 255};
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
        white_texture_       = std::make_unique<Texture2D>(fallback_spec, white_px, sizeof(white_px));
        flat_normal_texture_ = std::make_unique<Texture2D>(fallback_spec, flat_normal_px, sizeof(flat_normal_px));

        mesh_vao_ = std::make_unique<VertexArray>(Vertex::layout());

        mesh_shader_ = shader_library_->load("mesh", "engine://shaders/mesh.shader");

        transforms_.reserve(1024);
        opaque_queue_.reserve(1024);
        transparent_queue_.reserve(256);
    }

    void SceneRenderer::shutdown() {
        opaque_queue_.clear();
        transparent_queue_.clear();
        transforms_.clear();
        transient_materials_.clear();
        last_bound_material_ = nullptr;
        last_bound_mesh_     = nullptr;
        mesh_shader_.reset();
        mesh_vao_.reset();
        flat_normal_texture_.reset();
        white_texture_.reset();
        light_ubo_.reset();
        material_ubo_.reset();
        frame_ubo_.reset();
        camera_ubo_.reset();
        shader_library_ = nullptr;
        render_context_ = nullptr;
    }

    void SceneRenderer::begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data) {
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");

        stats_ = {};
        transforms_.clear();
        opaque_queue_.clear();
        transparent_queue_.clear();
        transient_materials_.clear();
        last_bound_material_ = nullptr;
        last_bound_mesh_     = nullptr;

        frustum_         = Frustum::from_view_projection(camera_data.view_projection);
        camera_position_ = glm::vec3(camera_data.position);

        // Reset lights to defaults each frame (callers can override via set_* / submit_point_light)
        light_data_ = LightUniformData{};

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        camera_ubo_->set_data(&camera_data, sizeof(CameraUniformData), 0);

        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        frame_ubo_->set_data(&frame_data, sizeof(FrameUniformData), 0);

        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
        light_ubo_->bind_uniform(LIGHT_UBO_BINDING);
    }

    void SceneRenderer::set_directional_light(const DirectionalLight& light) {
        const float len                             = glm::length(light.direction);
        const glm::vec3 dir                         = len > 1e-6f ? (light.direction / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        light_data_.directional.direction_intensity = glm::vec4(dir, light.intensity);
        light_data_.directional.color_pad           = glm::vec4(light.color, 0.0f);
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

        // (Future offscreen pre-passes, e.g. render_shadow_pass(), run here)

        // 2. Main render target passes
        begin_render_target(target_framebuffer, default_fb_width, default_fb_height);
        render_opaque_pass();
        // (Future skybox pass runs here)
        render_transparent_pass();
        end_render_target(target_framebuffer);

        // (Future post-process / resolve passes run here)
    }

    void SceneRenderer::submit(const RenderObject& object) {
        if (!object.mesh) return;

        static const Material default_material{};

        const Mesh& mesh      = *object.mesh;
        const auto& submeshes = mesh.submeshes();
        const auto& materials = mesh.materials();
        const auto xf_index   = static_cast<uint32_t>(transforms_.size());
        transforms_.push_back(object.transform);
        ++stats_.submitted_objects;

        for (uint32_t i = 0; i < static_cast<uint32_t>(submeshes.size()); ++i) {
            const Submesh& submesh = submeshes[i];
            if (submesh.index_count == 0) continue;

            ++stats_.submitted_submeshes;

            const bool has_sub_bounds = (submesh.bounds.min != submesh.bounds.max);
            const AABB& local_bounds  = has_sub_bounds ? submesh.bounds : mesh.bounds();
            const AABB world_bounds   = Frustum::transform_aabb(local_bounds, object.transform);

            if (settings_.frustum_culling && !frustum_.intersects_aabb(world_bounds)) {
                ++stats_.culled_submeshes;
                continue;
            }

            const Material* mat = object.material_override
                                      ? object.material_override
                                      : (submesh.material_index < materials.size()
                                             ? &materials[submesh.material_index]
                                             : &default_material);

            const glm::vec3 world_center = (world_bounds.min + world_bounds.max) * 0.5f;
            const glm::vec3 delta        = world_center - camera_position_;
            const float dist_sq          = glm::dot(delta, delta);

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

        const uint32_t fb_width  = target_framebuffer ? target_framebuffer->spec().width : context.window.width();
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
            camera_data.view            = override_camera->view();
            camera_data.projection      = override_camera->projection();
            camera_data.view_projection = override_camera->view_projection();
            camera_data.position        = glm::vec4(override_camera->position(), 1.0f);
        }
        else {
            auto found_camera        = false;
            const float aspect_ratio = static_cast<float>(fb_width) / static_cast<float>(fb_height);

            auto camera_view = scene->view<TransformComponent, CameraComponent>(exclude<DisabledComponent>);
            for (const auto& [entity_handle, transform, camera_comp] : camera_view.each()) {
                if (!camera_comp.is_primary) continue;

                camera_comp.set_aspect_ratio(aspect_ratio);
                camera_comp.update_matrices(transform);

                camera_data.view            = camera_comp.view();
                camera_data.projection      = camera_comp.projection();
                camera_data.view_projection = camera_comp.view_projection();
                camera_data.position        = glm::vec4(transform.position, 1.0f);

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

        // Lighting: if the scene contains any DirectionalLightComponent, let it own the sun
        // (so disabling it in the Hierarchy actually turns it off); otherwise keep the default studio light.
        const auto all_dir_lights = scene->view<DirectionalLightComponent>();
        if (!all_dir_lights.empty()) {
            bool found_active_dir      = false;
            const auto active_dir_view = scene->view<TransformComponent, DirectionalLightComponent>(exclude<DisabledComponent>);
            for (const auto& [entity_handle, transform, dir_light] : active_dir_view.each()) {
                set_directional_light(DirectionalLight{
                                          .direction = -transform.get_forward(),
                                          .color     = dir_light.color,
                                          .intensity = dir_light.intensity
                                      });
                found_active_dir = true;
                break;
            }
            if (!found_active_dir) {
                set_directional_light(DirectionalLight{
                                          .direction = {0.0f, 1.0f, 0.0f},
                                          .color     = {0.0f, 0.0f, 0.0f},
                                          .intensity = 0.0f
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

            Entity entity{entity_handle, scene.get()};
            if (entity.has_component<MaterialComponent>()) {
                const auto& mat_comp = entity.get_component<MaterialComponent>();
                Material override_mat{
                    .albedo_map             = context.assets.get<Texture2D>(mat_comp.texture_handle),
                    .normal_map             = context.assets.get<Texture2D>(mat_comp.normal_texture_handle),
                    .metallic_roughness_map = context.assets.get<Texture2D>(mat_comp.metallic_roughness_texture_handle),
                    .base_color_factor      = mat_comp.color,
                    .metallic_factor        = mat_comp.metallic,
                    .roughness_factor       = mat_comp.roughness
                };
                submit(mesh_asset.get(), transform.get_matrix(), std::move(override_mat));
            }
            else {
                submit(mesh_asset.get(), transform.get_matrix());
            }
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

    void SceneRenderer::sort_queues() {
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

        stats_.opaque_draws      = static_cast<uint32_t>(opaque_queue_.size());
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
        last_bound_mesh_     = nullptr;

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
        const Texture2D& mr     = material.metallic_roughness_map ? *material.metallic_roughness_map : *white_texture_;
        const Texture2D& ao     = material.ao_map ? *material.ao_map : *white_texture_;
        const Texture2D& emiss  = material.emissive_map ? *material.emissive_map : *white_texture_;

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
