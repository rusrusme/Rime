//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <algorithm>
#include <array>
#include <memory>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "asset/AssetManager.hpp"
#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Framebuffer.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/Texture.hpp"
#include "render/VertexArray.hpp"
#include "render/Shader.hpp"

using namespace engine;

class ModelTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        std::string shader_path = std::string(TEST_SOURCE_DIRECTORY) + "/model.test.shader";
        shader_ = context.assets.get<Shader>(shader_path);
        CORE_ASSERT(shader_ && shader_->valid(), "Failed to load model.test.shader");

        mesh_ = context.assets.get<Mesh>("assets://models/rusty.glb");
        CORE_ASSERT(mesh_ && mesh_->index_count() > 0, "Failed to load models/rusty.glb");

        // Compute normalization transform from local AABB so any model scale fits the viewport
        if (mesh_->bounds().valid()) {
            model_center_ = mesh_->bounds().center();
            const glm::vec3 size = mesh_->bounds().size();
            const float max_dim = std::max({size.x, size.y, size.z});
            model_scale_ = max_dim > 0.0001f ? (1.6f / max_dim) : 1.0f;
        }

        const TextureSpec fallback_spec{
            .width            = 1,
            .height           = 1,
            .format           = TextureFormat::RGBA8,
            .min_filter       = TextureFilter::Nearest,
            .mag_filter       = TextureFilter::Nearest,
            .generate_mipmaps = false
        };

        constexpr std::array<uint8_t, 4> white_px{255, 255, 255, 255};
        constexpr std::array<uint8_t, 4> flat_normal_px{128, 128, 255, 255};

        white_texture_ = Texture2D(fallback_spec, white_px.data(), white_px.size());
        flat_normal_texture_ = Texture2D(fallback_spec, flat_normal_px.data(), flat_normal_px.size());

        vao_ = VertexArray(Vertex::layout());
        fbo_ = Framebuffer({
            .width       = context.window.width(),
            .height      = context.window.height(),
            .samples     = 1,
            .attachments = {
                TextureFormat::RGBA8,
                TextureFormat::Depth24Stencil8
            }
        });

        CORE_INFO("Loaded rusty.glb: vertices={}, indices={}, submeshes={}, materials={}",
                  mesh_->vertex_count(), mesh_->index_count(),
                  mesh_->submeshes().size(), mesh_->materials().size());

        for (size_t i = 0; i < mesh_->materials().size(); ++i) {
            const auto& m = mesh_->materials()[i];
            CORE_INFO("  Material [{}] '{}': albedo={}, normal={}, mr={}, base=({:.2f},{:.2f},{:.2f}), M={:.2f}, R={:.2f}",
                      i, m.name, m.albedo_map != nullptr, m.normal_map != nullptr,
                      m.metallic_roughness_map != nullptr,
                      m.base_color_factor.r, m.base_color_factor.g, m.base_color_factor.b,
                      m.metallic_factor, m.roughness_factor);
        }
    }

    void on_update(SystemContext& /*context*/, const float dt) override {
        angle_ += dt * 0.6f;
    }

    void on_render(SystemContext& context, float /*dt*/) override {
        const uint32_t width = context.window.width();
        const uint32_t height = context.window.height();
        if (width == 0 || height == 0) return;

        fbo_.resize(width, height);
        fbo_.bind();
        fbo_.clear_color(0, 0.12f, 0.16f, 0.22f, 1.0f);
        fbo_.clear_depth(1.0f);

        constexpr glm::vec3 cam_pos{0.0f, 0.6f, 2.8f};
        const float aspect = static_cast<float>(width) / static_cast<float>(height);
        const glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.05f, 100.0f);
        const glm::mat4 view = glm::lookAt(cam_pos, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        glm::mat4 model(1.0f);
        model = glm::rotate(model, angle_, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(model_scale_));
        model = glm::translate(model, -model_center_);

        shader_->bind();
        shader_->set_mat4("u_ViewProj", proj * view);
        shader_->set_mat4("u_Model", model);
        shader_->set_vec3("u_CameraPos", cam_pos);

        vao_.bind();
        vao_.bind_vertex_buffer(mesh_->vertex_buffer());
        vao_.bind_index_buffer(mesh_->index_buffer());

        for (const auto& submesh : mesh_->submeshes()) {
            const Texture2D* albedo = &white_texture_;
            const Texture2D* normal = &flat_normal_texture_;
            const Texture2D* mr = &white_texture_;
            glm::vec4 base_color{1.0f};
            float metallic = 0.0f;
            float roughness = 1.0f;

            if (submesh.material_index < mesh_->materials().size()) {
                const auto& mat = mesh_->materials()[submesh.material_index];
                base_color = mat.base_color_factor;
                metallic = mat.metallic_factor;
                roughness = mat.roughness_factor;
                if (mat.albedo_map && mat.albedo_map->valid()) albedo = mat.albedo_map.get();
                if (mat.normal_map && mat.normal_map->valid()) normal = mat.normal_map.get();
                if (mat.metallic_roughness_map && mat.metallic_roughness_map->valid()) mr = mat.metallic_roughness_map.get();
            }

            albedo->bind(0);
            normal->bind(1);
            mr->bind(2);

            shader_->set_vec4("u_BaseColor", base_color);
            shader_->set_float("u_Metallic", metallic);
            shader_->set_float("u_Roughness", roughness);

            context.render_context.draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);
        }

        Framebuffer::unbind();
        fbo_.blit_to_screen(width, height);
    }

private:
    std::shared_ptr<Shader> shader_;
    std::shared_ptr<Mesh> mesh_;
    Texture2D white_texture_;
    Texture2D flat_normal_texture_;
    VertexArray vao_;
    Framebuffer fbo_;

    glm::vec3 model_center_{0.0f};
    float model_scale_ = 1.0f;
    float angle_ = 0.0f;
};