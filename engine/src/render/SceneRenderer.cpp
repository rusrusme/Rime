//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/SceneRenderer.hpp"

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

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);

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
        opaque_queue_.reserve(1024);
    }

    void SceneRenderer::shutdown() {
        opaque_queue_.clear();
        transient_materials_.clear();
        last_bound_material_ = nullptr;
        mesh_shader_.reset();
        mesh_vao_.reset();
        flat_normal_texture_.reset();
        white_texture_.reset();
        material_ubo_.reset();
        frame_ubo_.reset();
        camera_ubo_.reset();
        shader_library_ = nullptr;
        render_context_ = nullptr;
    }

    void SceneRenderer::begin_scene(const CameraUniformData& camera_data, const FrameUniformData& frame_data) {
        CORE_ASSERT(render_context_ != nullptr, "SceneRenderer::init() must be called first");

        opaque_queue_.clear();
        transient_materials_.clear();
        last_bound_material_ = nullptr;

        camera_ubo_->bind_uniform(CAMERA_UBO_BINDING);
        camera_ubo_->set_data(&camera_data, sizeof(CameraUniformData), 0);

        frame_ubo_->bind_uniform(FRAME_UBO_BINDING);
        frame_ubo_->set_data(&frame_data, sizeof(FrameUniformData), 0);

        material_ubo_->bind_uniform(MATERIAL_UBO_BINDING);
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

    void SceneRenderer::submit(const Mesh* mesh, const glm::mat4& transform, const Material* material_override) {
        if (!mesh) return;
        opaque_queue_.push_back(RenderObject{
                                    .mesh              = mesh,
                                    .transform         = transform,
                                    .material_override = material_override
                                });
    }

    void SceneRenderer::submit(const Mesh* mesh, const glm::mat4& transform, Material material_override) {
        if (!mesh) return;
        const Material& stored = transient_materials_.emplace_back(std::move(material_override));
        opaque_queue_.push_back(RenderObject{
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

    void SceneRenderer::execute_opaque_pass() {
        if (!mesh_shader_ || !mesh_shader_->valid() || opaque_queue_.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(*render_context_, "Opaque Pass");
        render_context_->apply_state(RenderState{
                                         .depth_test  = true,
                                         .depth_write = true,
                                         .blend_mode  = BlendMode::None
                                     });

        mesh_shader_->bind();
        mesh_vao_->bind();
        last_bound_material_ = nullptr;

        static const Material default_material{};

        for (const auto& obj : opaque_queue_) {
            const Mesh& mesh = *obj.mesh;

            mesh_vao_->bind_vertex_buffer(mesh.vertex_buffer());
            mesh_vao_->bind_index_buffer(mesh.index_buffer());
            mesh_shader_->set_mat4("u_Model", obj.transform);

            const auto& materials = mesh.materials();
            for (const auto& submesh : mesh.submeshes()) {
                const Material& mat = obj.material_override
                                          ? *obj.material_override
                                          : (submesh.material_index < materials.size()
                                                 ? materials[submesh.material_index]
                                                 : default_material);

                bind_material(mat);
                render_context_->set_cull_mode(mat.double_sided ? CullMode::None : CullMode::Back);
                render_context_->draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);
            }
        }

        Shader::unbind();
    }

    void SceneRenderer::bind_material(const Material& material) {
        if (last_bound_material_ == &material) {
            return;
        }
        last_bound_material_ = &material;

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
}
