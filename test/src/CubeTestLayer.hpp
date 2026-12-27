//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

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

class CubeTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        // 1. Shader via AssetManager -> ShaderLibrary -> ShaderPreprocessor
        std::string shader_path = std::string(TEST_SOURCE_DIRECTORY) + "/cube.test.shader";
        shader_ = context.assets.get<Shader>(shader_path);
        CORE_ASSERT(shader_ && shader_->valid(), "Failed to load cube.test.shader");

        // 2. Mesh via AssetManager (swap path to "assets/models/your_model.glb" to test glTF + materials)
        mesh_ = context.assets.get<Mesh>("primitive://cube");
        CORE_ASSERT(mesh_ && mesh_->index_count() > 0, "Failed to load mesh");

        // 3. Procedural 8x8 checkerboard Texture2D (fallback when mesh has no albedo map)
        std::array<uint32_t, 64> pixels{};
        for (uint32_t y = 0; y < 8; ++y) {
            for (uint32_t x = 0; x < 8; ++x) {
                const bool light = ((x + y) % 2) == 0;
                pixels[y * 8 + x] = light ? 0xFFE6E6E6u : 0xFF3A4F66u;
            }
        }

        TextureSpec tex_spec{
            .width            = 8,
            .height           = 8,
            .format           = TextureFormat::RGBA8,
            .min_filter       = TextureFilter::Nearest,
            .mag_filter       = TextureFilter::Nearest,
            .generate_mipmaps = false
        };
        fallback_texture_ = Texture2D(tex_spec, pixels.data(), pixels.size() * sizeof(uint32_t));
        CORE_ASSERT(fallback_texture_.valid(), "Failed to create fallback Texture2D");

        // 4. VAO using Vertex::layout()
        vao_ = VertexArray(Vertex::layout());
        CORE_ASSERT(vao_.valid(), "Failed to create VertexArray");

        // 5. Offscreen Framebuffer
        fbo_ = Framebuffer({
            .width       = context.window.width(),
            .height      = context.window.height(),
            .samples     = 1,
            .attachments = {
                TextureFormat::RGBA8,
                TextureFormat::Depth24Stencil8
            }
        });
        CORE_ASSERT(fbo_.valid(), "Failed to create Framebuffer");

        CORE_INFO("Asset & Mesh test ready (vertices={}, indices={}, submeshes={}, materials={})",
                  mesh_->vertex_count(), mesh_->index_count(),
                  mesh_->submeshes().size(), mesh_->materials().size());
    }

    void on_update(SystemContext& /*context*/, const float dt) override {
        angle_ += dt * 0.9f;
    }

    void on_render(SystemContext& context, float /*dt*/) override {
        const uint32_t width = context.window.width();
        const uint32_t height = context.window.height();
        if (width == 0 || height == 0) return;

        fbo_.resize(width, height);
        fbo_.bind();
        fbo_.clear_color(0, 0.12f, 0.25f, 0.35f, 1.0f);
        fbo_.clear_depth(1.0f);

        const float aspect = static_cast<float>(width) / static_cast<float>(height);
        const glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        const glm::mat4 view = glm::lookAt(glm::vec3(0.0f, 1.2f, 3.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 model = glm::rotate(glm::mat4(1.0f), angle_, glm::vec3(0.35f, 1.0f, 0.15f));

        shader_->bind();
        shader_->set_mat4("u_ViewProj", proj * view);
        shader_->set_mat4("u_Model", model);

        vao_.bind();
        vao_.bind_vertex_buffer(mesh_->vertex_buffer());
        vao_.bind_index_buffer(mesh_->index_buffer());

        for (const auto& submesh : mesh_->submeshes()) {
            const Texture2D* albedo = &fallback_texture_;
            glm::vec4 base_color{1.0f};

            if (submesh.material_index < mesh_->materials().size()) {
                const auto& mat = mesh_->materials()[submesh.material_index];
                base_color = mat.base_color_factor;
                if (mat.albedo_map && mat.albedo_map->valid()) {
                    albedo = mat.albedo_map.get();
                }
            }

            albedo->bind(0);
            shader_->set_vec4("u_BaseColor", base_color);
            context.render_context.draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);
        }

        Framebuffer::unbind();
        fbo_.blit_to_screen(width, height);
    }

private:
    std::shared_ptr<Shader> shader_;
    std::shared_ptr<Mesh> mesh_;
    Texture2D fallback_texture_;
    VertexArray vao_;
    Framebuffer fbo_;
    float angle_ = 0.0f;
};
