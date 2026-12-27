//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/SceneRenderer.hpp"

#include "asset/AssetManager.hpp"
#include "core/Assertions.hpp"
#include "core/Instrumentor.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Camera.hpp"
#include "render/Framebuffer.hpp"
#include "render/Material.hpp"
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
        frame_ubo_  = std::make_unique<Buffer>(sizeof(FrameUniformData), nullptr, BufferUsage::Dynamic);

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);

        mesh_vao_ = std::make_unique<VertexArray>(BufferLayout{
            {ShaderDataType::Float3, "a_Position"},
            {ShaderDataType::Float3, "a_Normal"},
            {ShaderDataType::Float2, "a_UV"},
            {ShaderDataType::Float4, "a_Tangent"}
        });

        mesh_shader_ = shader_library_->load("mesh", "engine://shaders/mesh.shader");
        opaque_queue_.reserve(1024);
    }

    void SceneRenderer::shutdown() {
        opaque_queue_.clear();
        mesh_shader_.reset();
        mesh_vao_.reset();
        frame_ubo_.reset();
        camera_ubo_.reset();
        shader_library_ = nullptr;
        render_context_ = nullptr;
    }

    void SceneRenderer::begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data) {
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");

        opaque_queue_.clear();

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        camera_ubo_->set_data(&camera_data, sizeof(CameraUniformData), 0);

        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        frame_ubo_->set_data(&frame_data, sizeof(FrameUniformData), 0);
    }

    void SceneRenderer::end_scene(Framebuffer* target_framebuffer,
                                  const uint32_t default_fb_width,
                                  const uint32_t default_fb_height) {
        CORE_ASSERT(render_context_ != nullptr);

        if (target_framebuffer) {
            target_framebuffer->bind();
            target_framebuffer->clear_color(0, 0.1f, 0.1f, 0.12f, 1.0f);
            target_framebuffer->clear_depth(1.0f);
        }
        else {
            render_context_->bind_default_framebuffer();
            render_context_->set_viewport(default_fb_width, default_fb_height);
            render_context_->clear(0.1f, 0.1f, 0.12f, 1.0f, ClearFlags::ColorDepth);
        }

        execute_opaque_pass();

        if (target_framebuffer) {
            Framebuffer::unbind();
        }
    }

    void SceneRenderer::submit(const RenderObject& object) {
        if (!object.mesh) return;
        opaque_queue_.push_back(object);
    }

    void SceneRenderer::submit(const Mesh* mesh, const glm::mat4& transform) {
        if (!mesh) return;
        opaque_queue_.push_back(RenderObject{
            .mesh                  = mesh,
            .transform             = transform,
            .use_material_override = false
        });
    }

    void SceneRenderer::submit(const Mesh* mesh,
                               const glm::mat4& transform,
                               const Texture2D* albedo_texture,
                               const Texture2D* normal_texture,
                               const Texture2D* metallic_roughness_texture,
                               const glm::vec4& albedo_color,
                               const float metallic,
                               const float roughness) {
        if (!mesh) return;
        opaque_queue_.push_back(RenderObject{
            .mesh                       = mesh,
            .transform                  = transform,
            .use_material_override      = true,
            .albedo_color               = albedo_color,
            .albedo_texture             = albedo_texture,
            .normal_texture             = normal_texture,
            .metallic_roughness_texture = metallic_roughness_texture,
            .metallic                   = metallic,
            .roughness                  = roughness
        });
    }

    void SceneRenderer::render_scene(const std::shared_ptr<Scene>& scene,
                                     SystemContext& context,
                                     const float delta_time,
                                     const Camera* override_camera,
                                     Framebuffer* target_framebuffer) {
        PROFILE_FUNCTION();
        if (!scene) return;

        CORE_ASSERT(render_context_ != nullptr);
        ScopedDebugGroup debug_group(*render_context_, "Scene Render");

        // Match these accessors to your Framebuffer.hpp and SystemContext.hpp / Window.hpp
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
            bool found_camera        = false;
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
                return;
            }
        }

        begin_scene(camera_data, frame_data);

        const auto mesh_view = scene->view<TransformComponent, MeshComponent>(exclude<DisabledComponent>);
        for (const auto& [entity_handle, transform, mesh_comp] : mesh_view.each()) {
            const std::shared_ptr<Mesh> mesh_asset = context.assets.get<Mesh>(mesh_comp.handle);
            if (!mesh_asset) continue;

            Entity entity{entity_handle, scene.get()};
            if (entity.has_component<MaterialComponent>()) {
                const auto& material    = entity.get_component<MaterialComponent>();
                const auto albedo_asset = context.assets.get<Texture2D>(material.texture_handle);
                const auto normal_asset = context.assets.get<Texture2D>(material.normal_texture_handle);
                const auto mr_asset     = context.assets.get<Texture2D>(material.metallic_roughness_texture_handle);

                submit(
                    mesh_asset.get(),
                    transform.get_matrix(),
                    albedo_asset.get(),
                    normal_asset.get(),
                    mr_asset.get(),
                    material.color,
                    material.metallic,
                    material.roughness
                );
            }
            else {
                submit(mesh_asset.get(), transform.get_matrix());
            }
        }

        end_scene(target_framebuffer, fb_width, fb_height);
    }

    void SceneRenderer::execute_opaque_pass() {
        if (!mesh_shader_ || !mesh_shader_->valid() || opaque_queue_.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(*render_context_, "Opaque Pass");
        render_context_->apply_state(RenderState{
            .depth_test  = true,
            .depth_write = true,
            .blend_mode  = BlendMode::None,
        });

        mesh_shader_->bind();
        mesh_vao_->bind();

        static const Material default_material{};

        for (const auto& obj : opaque_queue_) {
            const Mesh& mesh = *obj.mesh;

            mesh_vao_->bind_vertex_buffer(mesh.vertex_buffer());
            mesh_vao_->bind_index_buffer(mesh.index_buffer());
            mesh_shader_->set_mat4("u_Model", obj.transform);

            const auto& materials = mesh.materials();
            for (const auto& submesh : mesh.submeshes()) {
                if (obj.use_material_override) {
                    bind_material(
                        *mesh_shader_,
                        obj.albedo_color,
                        obj.metallic,
                        obj.roughness,
                        obj.albedo_texture,
                        obj.normal_texture,
                        obj.metallic_roughness_texture
                    );
                    render_context_->set_cull_mode(CullMode::Back);
                }
                else {
                    const Material& mat = submesh.material_index < materials.size()
                                              ? materials[submesh.material_index]
                                              : default_material;

                    bind_material(
                        *mesh_shader_,
                        mat.base_color_factor,
                        mat.metallic_factor,
                        mat.roughness_factor,
                        mat.albedo_map.get(),
                        mat.normal_map.get(),
                        mat.metallic_roughness_map.get()
                    );
                    render_context_->set_cull_mode(mat.double_sided ? CullMode::None : CullMode::Back);
                }

                render_context_->draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);
            }
        }

        Shader::unbind();
    }

    void SceneRenderer::bind_material(const Shader& shader,
                                      const glm::vec4& base_color,
                                      const float metallic,
                                      const float roughness,
                                      const Texture2D* albedo_map,
                                      const Texture2D* normal_map,
                                      const Texture2D* metallic_roughness_map) const {
        shader.set_vec4("u_BaseColor", base_color);
        shader.set_float("u_MetallicFactor", metallic);
        shader.set_float("u_RoughnessFactor", roughness);

        if (albedo_map) {
            albedo_map->bind(0);
            shader.set_int("u_HasAlbedoMap", 1);
        }
        else {
            shader.set_int("u_HasAlbedoMap", 0);
        }

        if (normal_map) {
            normal_map->bind(1);
            shader.set_int("u_HasNormalMap", 1);
        }
        else {
            shader.set_int("u_HasNormalMap", 0);
        }

        if (metallic_roughness_map) {
            metallic_roughness_map->bind(2);
            shader.set_int("u_HasMetallicRoughnessMap", 1);
        }
        else {
            shader.set_int("u_HasMetallicRoughnessMap", 0);
        }
    }
}
