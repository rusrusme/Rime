//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Buffer.hpp"
#include "render/BufferLayout.hpp"
#include "render/Framebuffer.hpp"
#include "render/RenderContext.hpp"
#include "render/VertexArray.hpp"
#include "render/shader/Shader.hpp"

using namespace engine;

class RenderTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        shader_ = Shader("Triangle", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec3 a_Color;
            out vec3 v_Color;
            void main() {
                v_Color = a_Color;
                gl_Position = vec4(a_Pos, 1.0);
            }

            #frag
            in vec3 v_Color;
            out vec4 o_Color;
            void main() {
                o_Color = vec4(v_Color, 1.0);
            }
        )", "");
        CORE_ASSERT(shader_.valid(), "Shader failed to compile");

        // 1. Buffer (static, dynamic, move semantics)
        constexpr float vertices[] = {
            -0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f,
            0.5f, -0.5f, 0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f,
        };
        constexpr uint32_t indices[] = {0, 1, 2};

        Buffer temp_vbo(sizeof(vertices), vertices, BufferUsage::Static);
        const uint32_t orig_id = temp_vbo.renderer_id();
        vbo_ = std::move(temp_vbo);
        CORE_ASSERT(!temp_vbo.valid() && vbo_.renderer_id() == orig_id, "Buffer move failed");

        ibo_ = Buffer(sizeof(indices), indices, BufferUsage::Static);

        ubo_ = Buffer(64, nullptr, BufferUsage::Dynamic);
        const float dummy[4] = {1.0f, 2.0f, 3.0f, 4.0f};
        ubo_.set_data(dummy, sizeof(dummy));
        ubo_.bind_uniform(0);

        // 2. BufferLayout + VertexArray
        BufferLayout layout = {
            {ShaderDataType::Float3, "a_Pos"},
            {ShaderDataType::Float3, "a_Color"}
        };
        CORE_ASSERT(layout.stride() == 24, "Unexpected vertex stride");

        vao_ = VertexArray(layout);
        CORE_ASSERT(vao_.valid(), "VertexArray creation failed");
        vao_.bind();
        vao_.bind_vertex_buffer(vbo_);
        vao_.bind_index_buffer(ibo_);

        // 3. Framebuffer (create + resize)
        fbo_ = Framebuffer({
            .width       = 640,
            .height      = 360,
            .samples     = 1,
            .attachments = {
                TextureFormat::RGBA8,
                TextureFormat::Depth24Stencil8
            }
        });
        CORE_ASSERT(fbo_.valid() && fbo_.color_attachment_count() == 1 && fbo_.depth_attachment_id() != 0);

        fbo_.resize(context.window.width(), context.window.height());
        CORE_ASSERT(fbo_.valid() && fbo_.width() == context.window.width() && fbo_.height() == context.window.height(),
                    "Framebuffer resize failed");

        CORE_INFO("Render smoke test passed (VBO={}, IBO={}, UBO={}, VAO={}, FBO={})",
                  vbo_.renderer_id(), ibo_.renderer_id(), ubo_.renderer_id(), vao_.renderer_id(), fbo_.renderer_id());
    }

    void on_render(SystemContext& context, float dt) override {
        if (context.window.width() == 0 || context.window.height() == 0) return;

        fbo_.resize(context.window.width(), context.window.height());
        fbo_.bind();
        fbo_.clear_color(0, 0.12f, 0.25f, 0.35f, 1.0f);
        fbo_.clear_depth(1.0f);

        shader_.bind();
        vao_.bind();
        context.render_context.draw_indexed(3);

        Framebuffer::unbind();
        fbo_.blit_to_screen(context.window.width(), context.window.height());
    }

    void on_detach(SystemContext& context) override {
        // Destroy GPU objects while the GL context is still alive
        fbo_ = {};
        vao_ = {};
        ubo_ = {};
        ibo_ = {};
        vbo_ = {};
    }

private:
    Buffer vbo_;
    Buffer ibo_;
    Buffer ubo_;
    VertexArray vao_;
    Framebuffer fbo_;
    Shader shader_;
};
