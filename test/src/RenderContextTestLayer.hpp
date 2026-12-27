//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <glm/glm.hpp>

#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Buffer.hpp"
#include "render/BufferLayout.hpp"
#include "render/RenderContext.hpp"
#include "render/Shader.hpp"
#include "render/VertexArray.hpp"

using namespace engine;

class RenderContextTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        const auto& caps = context.render_context.capabilities();
        CORE_INFO("GPU Capabilities:");
        CORE_INFO("  Max Anisotropy:      {}", caps.max_anisotropy);
        CORE_INFO("  Max MSAA Samples:    {}", caps.max_samples);
        CORE_INFO("  Max Texture Units:   {}", caps.max_texture_units);
        CORE_INFO("  Max Color Attach:    {}", caps.max_color_attachments);
        CORE_INFO("  Max UBO Bindings:    {}", caps.max_ubo_bindings);
        CORE_INFO("  Max SSBO Bindings:   {}", caps.max_ssbo_bindings);
        CORE_INFO("  UBO Offset Align:    {}", caps.ubo_offset_alignment);
        CORE_INFO("  Max Compute Invocs:  {}", caps.max_compute_work_group_invocs);

        CORE_ASSERT(caps.max_anisotropy >= 1.0f, "Invalid max_anisotropy");
        CORE_ASSERT(caps.max_texture_units >= 16, "Invalid max_texture_units");
        CORE_ASSERT(caps.max_color_attachments >= 4, "Invalid max_color_attachments");
        CORE_ASSERT(caps.ubo_offset_alignment > 0, "Invalid ubo_offset_alignment");

        // 1. Compute shader writing 8 animated RGBA colors into SSBO binding 0
        compute_shader_ = Shader("RHITestCompute", R"(
            #comp
            layout(local_size_x = 8, local_size_y = 1, local_size_z = 1) in;

            layout(std430, binding = 0) buffer InstanceColors {
                vec4 colors[];
            };

            uniform float u_Time;

            void main() {
                uint i = gl_GlobalInvocationID.x;
                float t = float(i) / 8.0;
                float r = 0.5 + 0.5 * sin(u_Time * 2.0 + t * 6.28318);
                float g = 0.5 + 0.5 * sin(u_Time * 2.0 + t * 6.28318 + 2.09439);
                float b = 0.5 + 0.5 * sin(u_Time * 2.0 + t * 6.28318 + 4.18879);
                colors[i] = vec4(r, g, b, 1.0);
            }
        )");
        CORE_ASSERT(compute_shader_.valid(), "Compute test shader failed to compile");

        // 2. Instanced shader reading SSBO colors via gl_InstanceID + gl_BaseInstance
        instanced_shader_ = Shader("RHITestInstanced", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec3 a_Color;

            layout(std430, binding = 0) readonly buffer InstanceColors {
                vec4 colors[];
            };

            uniform vec2 u_Origin;
            uniform vec2 u_Scale;
            uniform float u_SpacingX;

            out vec4 v_Color;

            void main() {
                int idx = gl_InstanceID + gl_BaseInstance;
                vec2 pos = a_Pos.xy * u_Scale + u_Origin + vec2(float(gl_InstanceID) * u_SpacingX, 0.0);
                v_Color = colors[idx];
                gl_Position = vec4(pos, a_Pos.z, 1.0);
            }

            #frag
            in vec4 v_Color;
            out vec4 o_Color;
            void main() {
                o_Color = v_Color;
            }
        )");
        CORE_ASSERT(instanced_shader_.valid(), "Instanced test shader failed to compile");

        // 3. Basic shader for state, depth, blend, cull, scissor, and topology tests
        basic_shader_ = Shader("RHITestBasic", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec3 a_Color;

            uniform vec3 u_Offset;
            uniform vec2 u_Scale;
            uniform vec4 u_Tint;

            out vec4 v_Color;

            void main() {
                vec3 pos = vec3(a_Pos.xy * u_Scale, a_Pos.z) + u_Offset;
                v_Color = vec4(a_Color, 1.0) * u_Tint;
                gl_Position = vec4(pos, 1.0);
            }

            #frag
            in vec4 v_Color;
            out vec4 o_Color;
            void main() {
                o_Color = v_Color;
            }
        )");
        CORE_ASSERT(basic_shader_.valid(), "Basic test shader failed to compile");

        // Unit quad (CCW front-facing in NDC)
        constexpr float quad_vertices[] = {
            // pos               // color (white so u_Tint controls color)
            -0.5f, -0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
             0.5f, -0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
             0.5f,  0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
            -0.5f,  0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
        };
        constexpr uint32_t quad_indices_u32[] = {0, 1, 2, 2, 3, 0};
        constexpr uint16_t quad_indices_u16[] = {0, 1, 2, 2, 3, 0};

        quad_vbo_     = Buffer(sizeof(quad_vertices), quad_vertices, BufferUsage::Static);
        quad_ibo_u32_ = Buffer(sizeof(quad_indices_u32), quad_indices_u32, BufferUsage::Static);
        quad_ibo_u16_ = Buffer(sizeof(quad_indices_u16), quad_indices_u16, BufferUsage::Static);

        // Non-indexed quad (6 verts) for draw_arrays_instanced
        constexpr float non_indexed_quad[] = {
            -0.5f, -0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
             0.5f, -0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
             0.5f,  0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
             0.5f,  0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
            -0.5f,  0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
            -0.5f, -0.5f, 0.0f,  1.0f, 1.0f, 1.0f,
        };
        array_quad_vbo_ = Buffer(sizeof(non_indexed_quad), non_indexed_quad, BufferUsage::Static);

        // Divider lines (PrimitiveTopology::Lines)
        constexpr float line_vertices[] = {
            -1.0f,  0.30f, 0.0f,  0.35f, 0.35f, 0.40f,
             1.0f,  0.30f, 0.0f,  0.35f, 0.35f, 0.40f,
            -1.0f, -0.35f, 0.0f,  0.35f, 0.35f, 0.40f,
             1.0f, -0.35f, 0.0f,  0.35f, 0.35f, 0.40f,
             0.0f,  0.30f, 0.0f,  0.35f, 0.35f, 0.40f,
             0.0f, -1.00f, 0.0f,  0.35f, 0.35f, 0.40f,
        };
        line_vbo_ = Buffer(sizeof(line_vertices), line_vertices, BufferUsage::Static);

        // Zig-zag strip (PrimitiveTopology::LineStrip & Points)
        constexpr float strip_vertices[] = {
            -0.85f, -0.88f, 0.0f,  1.0f, 0.4f, 0.2f,
            -0.65f, -0.78f, 0.0f,  1.0f, 0.8f, 0.2f,
            -0.45f, -0.88f, 0.0f,  0.4f, 1.0f, 0.4f,
            -0.25f, -0.78f, 0.0f,  0.2f, 0.8f, 1.0f,
            -0.08f, -0.88f, 0.0f,  0.8f, 0.4f, 1.0f,
        };
        strip_vbo_ = Buffer(sizeof(strip_vertices), strip_vertices, BufferUsage::Static);

        // SSBO for 8 vec4 colors
        color_ssbo_ = Buffer(8 * sizeof(glm::vec4), nullptr, BufferUsage::Dynamic);

        const BufferLayout layout = {
            {ShaderDataType::Float3, "a_Pos"},
            {ShaderDataType::Float3, "a_Color"}
        };
        vao_ = VertexArray(layout);
        CORE_ASSERT(vao_.valid(), "VAO creation failed");

        CORE_INFO("RenderContextTestLayer initialized");
    }

    void on_render(SystemContext& context, const float dt) override {
        const uint32_t w = context.window.width();
        const uint32_t h = context.window.height();
        if (w == 0 || h == 0) return;

        time_ += dt;
        auto& ctx = context.render_context;

        ScopedDebugGroup frame_group(ctx, "RenderContextTestLayer");
        ctx.bind_default_framebuffer();
        ctx.set_viewport(w, h);

        // -----------------------------------------------------------------
        // 1. Clear + Write-Mask Restoration Test
        //    Disable color/depth writes -> clear() must still clear ->
        //    then restore color_write=false so the bright red fullscreen
        //    quad below MUST NOT appear on screen.
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "1. Clear & Write-Mask Restoration");
            ctx.reset_state();
            ctx.set_color_write(false);
            ctx.set_depth_write(false);
            ctx.clear(0.08f, 0.09f, 0.11f, 1.0f, ClearFlags::ColorDepth, 1.0f);

            basic_shader_.bind();
            vao_.bind();
            vao_.bind_vertex_buffer(quad_vbo_);
            vao_.bind_index_buffer(quad_ibo_u32_);
            basic_shader_.set_vec3("u_Offset", {0.0f, 0.0f, 0.0f});
            basic_shader_.set_vec2("u_Scale", {2.0f, 2.0f});
            basic_shader_.set_vec4("u_Tint", {1.0f, 0.0f, 0.0f, 1.0f});
            ctx.draw_indexed(6); // Must be masked out!

            ctx.set_color_write(true);
            ctx.set_depth_write(true);
        }

        // -----------------------------------------------------------------
        // 2. Compute + Memory Barrier + Instanced Draws (Indexed & Arrays)
        //    Top row: 8 quads via draw_indexed_instanced (colors from SSBO)
        //    2nd row: 4 quads via draw_arrays_instanced with base_instance=4
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "2. Compute + Instanced Draws");
            color_ssbo_.bind_storage(0);
            compute_shader_.bind();
            compute_shader_.set_float("u_Time", time_);
            ctx.dispatch_compute(1, 1, 1);
            ctx.memory_barrier(MemoryBarrier::ShaderStorage);

            ctx.apply_state(RenderState{
                .depth_test  = false,
                .depth_write = false,
                .blend_mode  = BlendMode::None,
                .cull_mode   = CullMode::Back
            });

            instanced_shader_.bind();
            vao_.bind();

            // Row A: 8 indexed instances (colors[0..7])
            vao_.bind_vertex_buffer(quad_vbo_);
            vao_.bind_index_buffer(quad_ibo_u32_);
            instanced_shader_.set_vec2("u_Origin", {-0.78f, 0.78f});
            instanced_shader_.set_vec2("u_Scale", {0.16f, 0.18f});
            instanced_shader_.set_float("u_SpacingX", 0.22f);
            ctx.draw_indexed_instanced(6, 8);

            // Row B: 4 non-indexed instances with base_instance = 4 (colors[4..7])
            vao_.bind_vertex_buffer(array_quad_vbo_);
            instanced_shader_.set_vec2("u_Origin", {-0.33f, 0.50f});
            instanced_shader_.set_vec2("u_Scale", {0.16f, 0.14f});
            instanced_shader_.set_float("u_SpacingX", 0.22f);
            ctx.draw_arrays_instanced(6, 4, 0, 4);
        }

        // -----------------------------------------------------------------
        // 3. Blending Modes (Middle-Left: Alpha, Additive, Multiply)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "3. Blending Modes");
            basic_shader_.bind();
            vao_.bind();
            vao_.bind_vertex_buffer(quad_vbo_);
            vao_.bind_index_buffer(quad_ibo_u32_);

            auto draw_blend_pair = [&](const float cx, const BlendMode mode) {
                ctx.set_blend_mode(BlendMode::None);
                basic_shader_.set_vec2("u_Scale", {0.18f, 0.28f});
                basic_shader_.set_vec3("u_Offset", {cx - 0.04f, 0.0f, 0.0f});
                basic_shader_.set_vec4("u_Tint", {0.9f, 0.2f, 0.2f, 1.0f});
                ctx.draw_indexed(6);

                ctx.set_blend_mode(mode);
                basic_shader_.set_vec3("u_Offset", {cx + 0.04f, -0.04f, 0.0f});
                basic_shader_.set_vec4("u_Tint", {0.1f, 0.8f, 0.9f, 0.55f});
                ctx.draw_indexed(6);
            };

            draw_blend_pair(-0.78f, BlendMode::Alpha);
            draw_blend_pair(-0.48f, BlendMode::Additive);
            draw_blend_pair(-0.18f, BlendMode::Multiply);
            ctx.set_blend_mode(BlendMode::None);
        }

        // -----------------------------------------------------------------
        // 4. CullMode, FrontFace, Wireframe & UInt16 Indices (Middle-Right)
        //    Left->Right:
        //      [1] CullMode::Back + CCW          -> Solid green (visible)
        //      [2] CullMode::Front + CCW         -> Culled (empty gap)
        //      [3] CullMode::Front + CW          -> Solid green (visible)
        //      [4] Wireframe + IndexType::UInt16 -> Green wireframe quad
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "4. Cull + FrontFace + Wireframe + UInt16");
            basic_shader_.bind();
            vao_.bind();
            vao_.bind_vertex_buffer(quad_vbo_);
            vao_.bind_index_buffer(quad_ibo_u32_);

            basic_shader_.set_vec2("u_Scale", {0.16f, 0.28f});
            basic_shader_.set_vec4("u_Tint", {0.25f, 0.85f, 0.45f, 1.0f});

            // [1] Back-face culled, CCW -> visible
            ctx.set_front_face(FrontFace::CounterClockwise);
            ctx.set_cull_mode(CullMode::Back);
            basic_shader_.set_vec3("u_Offset", {0.16f, 0.0f, 0.0f});
            ctx.draw_indexed(6);

            // [2] Front-face culled, CCW -> invisible gap
            ctx.set_cull_mode(CullMode::Front);
            basic_shader_.set_vec3("u_Offset", {0.38f, 0.0f, 0.0f});
            ctx.draw_indexed(6);

            // [3] Front-face culled, CW -> visible again
            ctx.set_front_face(FrontFace::Clockwise);
            basic_shader_.set_vec3("u_Offset", {0.60f, 0.0f, 0.0f});
            ctx.draw_indexed(6);

            // [4] Wireframe + UInt16 index buffer
            ctx.set_front_face(FrontFace::CounterClockwise);
            ctx.set_cull_mode(CullMode::None);
            ctx.set_wireframe(true);
            vao_.bind_index_buffer(quad_ibo_u16_);
            basic_shader_.set_vec3("u_Offset", {0.82f, 0.0f, 0.0f});
            ctx.draw_indexed(6, 0, 0, PrimitiveTopology::Triangles, IndexType::UInt16);
            ctx.set_wireframe(false);
        }

        // -----------------------------------------------------------------
        // 5. DepthFunc Tests (Bottom-Left)
        //    Blue quad at z=0.0 -> Yellow quad BEHIND at z=0.5 with
        //    DepthFunc::Greater (only occluded overlap draws!) ->
        //    Grey quad at z=1.0 with DepthFunc::LessEqual (skybox depth).
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "5. DepthFunc (Less / Greater / LessEqual)");
            ctx.apply_state(RenderState{
                .depth_test  = true,
                .depth_write = true,
                .depth_func  = DepthFunc::Less,
                .blend_mode  = BlendMode::None,
                .cull_mode   = CullMode::Back
            });

            basic_shader_.bind();
            vao_.bind();
            vao_.bind_vertex_buffer(quad_vbo_);
            vao_.bind_index_buffer(quad_ibo_u32_);

            // Blue occluder at z = 0.0
            basic_shader_.set_vec2("u_Scale", {0.30f, 0.24f});
            basic_shader_.set_vec3("u_Offset", {-0.55f, -0.56f, 0.0f});
            basic_shader_.set_vec4("u_Tint", {0.2f, 0.45f, 0.95f, 1.0f});
            ctx.draw_indexed(6);

            // Yellow quad behind (z = 0.5), DepthFunc::Greater -> draws ONLY inside blue overlap
            ctx.set_depth_func(DepthFunc::Greater);
            ctx.set_depth_write(false);
            basic_shader_.set_vec2("u_Scale", {0.30f, 0.24f});
            basic_shader_.set_vec3("u_Offset", {-0.43f, -0.56f, 0.5f});
            basic_shader_.set_vec4("u_Tint", {1.0f, 0.85f, 0.15f, 1.0f});
            ctx.draw_indexed(6);

            // Skybox-style quad at NDC z = 1.0 (exact clear depth), DepthFunc::LessEqual -> visible beside blue
            ctx.set_depth_func(DepthFunc::LessEqual);
            basic_shader_.set_vec2("u_Scale", {0.16f, 0.24f});
            basic_shader_.set_vec3("u_Offset", {-0.18f, -0.56f, 1.0f});
            basic_shader_.set_vec4("u_Tint", {0.55f, 0.55f, 0.65f, 1.0f});
            ctx.draw_indexed(6);
        }

        // -----------------------------------------------------------------
        // 6. Scissor Test (Bottom-Right)
        //    Full magenta quad clipped cleanly to its left half.
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "6. Scissor Test");
            ctx.set_depth_test(false);
            ctx.set_scissor_test(true);
            ctx.set_scissor_rect(w / 2, 0, w / 4, h / 2);

            basic_shader_.bind();
            vao_.bind();
            vao_.bind_vertex_buffer(quad_vbo_);
            vao_.bind_index_buffer(quad_ibo_u32_);
            basic_shader_.set_vec2("u_Scale", {0.70f, 0.36f});
            basic_shader_.set_vec3("u_Offset", {0.50f, -0.68f, 0.0f});
            basic_shader_.set_vec4("u_Tint", {0.85f, 0.25f, 0.75f, 1.0f});
            ctx.draw_indexed(6);

            ctx.set_scissor_test(false);
        }

        // -----------------------------------------------------------------
        // 7. Non-Triangle Topologies (Lines, LineStrip, Points)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "7. Lines, LineStrip & Points");
            ctx.set_depth_test(false);

            basic_shader_.bind();
            basic_shader_.set_vec3("u_Offset", {0.0f, 0.0f, 0.0f});
            basic_shader_.set_vec2("u_Scale", {1.0f, 1.0f});
            basic_shader_.set_vec4("u_Tint", {1.0f, 1.0f, 1.0f, 1.0f});

            vao_.bind();

            // Section divider grid (Lines)
            vao_.bind_vertex_buffer(line_vbo_);
            ctx.draw_arrays(6, 0, PrimitiveTopology::Lines);

            // Bottom-left rainbow zig-zag (LineStrip + Points)
            vao_.bind_vertex_buffer(strip_vbo_);
            ctx.draw_arrays(5, 0, PrimitiveTopology::LineStrip);
            ctx.draw_arrays(5, 0, PrimitiveTopology::Points);
        }

        ctx.reset_state();
    }

    void on_detach(SystemContext& context) override {}

private:
    Shader compute_shader_;
    Shader instanced_shader_;
    Shader basic_shader_;

    Buffer quad_vbo_;
    Buffer quad_ibo_u32_;
    Buffer quad_ibo_u16_;
    Buffer array_quad_vbo_;
    Buffer line_vbo_;
    Buffer strip_vbo_;
    Buffer color_ssbo_;

    VertexArray vao_;
    float time_{0.0f};
};