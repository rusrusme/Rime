//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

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

class BufferVertexArrayTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        // -----------------------------------------------------------------
        // 0. Buffer::copy_to() + Buffer::get_data() sub-range verification
        // -----------------------------------------------------------------
        {
            constexpr std::array<uint32_t, 8> src_vals = {10, 20, 30, 40, 50, 60, 70, 80};
            constexpr std::array<uint32_t, 8> zeros = {};

            const Buffer src(sizeof(src_vals), src_vals.data(), BufferUsage::Static);
            Buffer dst(sizeof(src_vals), zeros.data(), BufferUsage::Dynamic);

            // Copy src[2..5] -> dst[4..7]
            src.copy_to(dst, 4 * sizeof(uint32_t), 2 * sizeof(uint32_t), 4 * sizeof(uint32_t));

            std::array<uint32_t, 8> readback = {};
            dst.get_data(readback.data(), sizeof(readback), 0);

            constexpr std::array<uint32_t, 8> expected = {0, 0, 0, 0, 30, 40, 50, 60};
            CORE_ASSERT(readback == expected, "Buffer copy_to / get_data mismatch");

            uint32_t single_val = 0;
            dst.get_data(&single_val, sizeof(uint32_t), 6 * sizeof(uint32_t));
            CORE_ASSERT(single_val == 50, "Buffer get_data offset read mismatch");

            CORE_INFO("Buffer copy_to + get_data verification passed");
        }

        // -----------------------------------------------------------------
        // 1. Shaders
        // -----------------------------------------------------------------
        // Bufferless fullscreen triangle (VertexArray::create_empty)
        bg_shader_ = Shader("Step3Bg", R"(
            #vert
            out vec2 v_UV;
            void main() {
                vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                                (gl_VertexID == 2) ? 3.0 : -1.0);
                v_UV = pos * 0.5 + 0.5;
                gl_Position = vec4(pos, 0.0, 1.0);
            }

            #frag
            in vec2 v_UV;
            uniform float u_Time;
            out vec4 o_Color;
            void main() {
                float d = length(v_UV - vec2(0.5));
                vec3 base = mix(vec3(0.11, 0.13, 0.17), vec3(0.05, 0.06, 0.08), smoothstep(0.0, 0.85, d));
                vec2 scaled = v_UV * vec2(32.0, 18.0);
                vec2 grid = abs(fract(scaled - 0.5) - 0.5) / fwidth(scaled);
                float line = 1.0 - min(min(grid.x, grid.y), 1.0);
                float pulse = 0.035 + 0.015 * sin(u_Time * 1.5);
                o_Color = vec4(base + vec3(pulse) * line, 1.0);
            }
        )");
        CORE_ASSERT(bg_shader_.valid(), "Step3Bg shader failed");

        // Multi-stream + instanced Mat4 / Float4 / UInt / UInt3 shader
        instanced_shader_ = Shader("Step3MultiStreamInstanced", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;
            layout(location = 2) in mat4 a_Transform; // locations 2, 3, 4, 5
            layout(location = 6) in vec4 a_Color;
            layout(location = 7) in uint a_PatternID;
            layout(location = 8) in uvec3 a_Extra;

            out vec2 v_UV;
            out vec4 v_Color;
            flat out uint v_PatternID;

            void main() {
                v_UV        = a_UV;
                v_Color     = a_Color;
                v_PatternID = a_PatternID + a_Extra.x;
                gl_Position = a_Transform * vec4(a_Pos, 1.0);
            }

            #frag
            in vec2 v_UV;
            in vec4 v_Color;
            flat in uint v_PatternID;
            out vec4 o_Color;

            void main() {
                float mask = 1.0;
                uint mode  = v_PatternID % 4u;

                if (mode == 0u) {
                    vec2 b = step(0.09, v_UV) * step(0.09, 1.0 - v_UV);
                    mask = mix(0.40, 1.0, b.x * b.y);
                }
                else if (mode == 1u) {
                    mask = mix(0.28, 1.0, step(0.5, fract(v_UV.y * 5.0)));
                }
                else if (mode == 2u) {
                    vec2 c = floor(v_UV * 4.0);
                    mask = mix(0.28, 1.0, mod(c.x + c.y, 2.0));
                }
                else {
                    float r = length(v_UV - vec2(0.5));
                    mask = mix(0.28, 1.0, step(0.16, r) * step(r, 0.38));
                }

                o_Color = vec4(v_Color.rgb * mask, v_Color.a);
            }
        )");
        CORE_ASSERT(instanced_shader_.valid(), "Step3MultiStreamInstanced shader failed");

        // bind_uniform_range() shader
        ubo_range_shader_ = Shader("Step3UboRange", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;

            layout(std140, binding = 0) uniform RangeBlock {
                vec4 u_Rect;  // xy = center, zw = scale
                vec4 u_Color;
            };

            out vec4 v_Color;
            void main() {
                vec2 p = a_Pos.xy * u_Rect.zw + u_Rect.xy;
                v_Color = u_Color;
                gl_Position = vec4(p, 0.0, 1.0);
            }

            #frag
            in vec4 v_Color;
            out vec4 o_Color;
            void main() {
                o_Color = v_Color;
            }
        )");
        CORE_ASSERT(ubo_range_shader_.valid(), "Step3UboRange shader failed");

        // bind_storage_range() shader
        ssbo_range_shader_ = Shader("Step3SsboRange", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;

            layout(std430, binding = 0) readonly buffer ColorSlice {
                vec4 colors[];
            };

            uniform vec2 u_Origin;
            uniform vec2 u_Scale;
            uniform float u_SpacingX;

            out vec4 v_Color;
            void main() {
                vec2 p = a_Pos.xy * u_Scale + u_Origin + vec2(float(gl_InstanceID) * u_SpacingX, 0.0);
                v_Color = colors[gl_InstanceID];
                gl_Position = vec4(p, 0.0, 1.0);
            }

            #frag
            in vec4 v_Color;
            out vec4 o_Color;
            void main() {
                o_Color = v_Color;
            }
        )");
        CORE_ASSERT(ssbo_range_shader_.valid(), "Step3SsboRange shader failed");

        // -----------------------------------------------------------------
        // 2. Split Vertex Buffers + Multi-Stream / Instanced VAOs
        // -----------------------------------------------------------------
        constexpr float positions[] = {
            -0.5f, -0.5f, 0.0f,
            0.5f, -0.5f, 0.0f,
            0.5f, 0.5f, 0.0f,
            -0.5f, 0.5f, 0.0f,
        };
        constexpr float uvs[] = {
            0.0f, 0.0f,
            1.0f, 0.0f,
            1.0f, 1.0f,
            0.0f, 1.0f,
        };
        constexpr uint32_t indices[] = {0, 1, 2, 2, 3, 0};

        pos_vbo_ = Buffer(sizeof(positions), positions, BufferUsage::Static);
        uv_vbo_ = Buffer(sizeof(uvs), uvs, BufferUsage::Static);
        quad_ibo_ = Buffer(sizeof(indices), indices, BufferUsage::Static);

        // 3-frame ring buffer using BufferUsage::Persistent (zero-copy mapped memory)
        instance_vbo_ = Buffer(RING_SLOTS * INSTANCE_COUNT * sizeof(InstanceData), nullptr, BufferUsage::Persistent);
        CORE_ASSERT(instance_vbo_.valid() && instance_vbo_.mapped_data() != nullptr,
                    "Persistent instance buffer mapping failed");

        // Attribute-less VAO for bufferless fullscreen draw
        empty_vao_ = VertexArray::create_empty();
        CORE_ASSERT(empty_vao_.valid() && empty_vao_.attribute_count() == 0, "Empty VAO creation failed");

        // Simple position-only VAO for UBO/SSBO range tests
        simple_vao_ = VertexArray(BufferLayout{{ShaderDataType::Float3, "a_Pos"}});
        simple_vao_.bind_vertex_buffer(pos_vbo_, 0);
        simple_vao_.bind_index_buffer(quad_ibo_);

        // 3-stream VAO: Stream 0 (pos), Stream 1 (uv), Stream 2 (per-instance Mat4 + Float4 + UInt + UInt3)
        instanced_vao_ = VertexArray::create({
            VertexStream{
                .layout        = {{ShaderDataType::Float3, "a_Pos"}},
                .binding_index = 0,
                .divisor       = 0
            },
            VertexStream{
                .layout        = {{ShaderDataType::Float2, "a_UV"}},
                .binding_index = 1,
                .divisor       = 0
            },
            VertexStream{
                .layout = {
                    {ShaderDataType::Mat4, "a_Transform"},
                    {ShaderDataType::Float4, "a_Color"},
                    {ShaderDataType::UInt, "a_PatternID"},
                    {ShaderDataType::UInt3, "a_Extra"}
                },
                .binding_index = 2,
                .divisor       = 1
            }
        });
        CORE_ASSERT(instanced_vao_.valid() && instanced_vao_.attribute_count() == 9,
                    "Multi-stream VAO attribute count mismatch");

        instanced_vao_.bind_vertex_buffer(pos_vbo_, 0);
        instanced_vao_.bind_vertex_buffer(uv_vbo_, 1);
        instanced_vao_.bind_index_buffer(quad_ibo_);

        // -----------------------------------------------------------------
        // 3. Packed UBO for bind_uniform_range()
        // -----------------------------------------------------------------
        const auto align_up = [](const size_t value, const size_t alignment) {
            return (value + alignment - 1) & ~(alignment - 1);
        };

        const size_t ubo_align = static_cast<size_t>(std::max(context.render_context.capabilities().ubo_offset_alignment, 16));
        ubo_stride_ = align_up(sizeof(RangeBlock), ubo_align);
        range_ubo_ = Buffer(3 * ubo_stride_, nullptr, BufferUsage::Dynamic);

        const std::array<RangeBlock, 3> blocks = {
            {
                {.rect = {-0.52f, -0.30f, 0.72f, 0.14f}, .color = {0.95f, 0.30f, 0.30f, 1.0f}},
                {.rect = {-0.52f, -0.52f, 0.72f, 0.14f}, .color = {0.25f, 0.88f, 0.48f, 1.0f}},
                {.rect = {-0.52f, -0.74f, 0.72f, 0.14f}, .color = {0.25f, 0.58f, 0.98f, 1.0f}},
            }
        };
        for (size_t i = 0; i < blocks.size(); ++i) {
            range_ubo_.set_data(&blocks[i], sizeof(RangeBlock), i * ubo_stride_);
        }

        // -----------------------------------------------------------------
        // 4. Packed SSBO for bind_storage_range() + GPU copy_to()
        // -----------------------------------------------------------------
        const size_t ssbo_align = std::max<size_t>(256, ubo_align);
        ssbo_stride_ = align_up(4 * sizeof(glm::vec4), ssbo_align);
        range_ssbo_ = Buffer(2 * ssbo_stride_, nullptr, BufferUsage::Dynamic);

        // Slice 0: uploaded via set_data (warm palette)
        constexpr std::array<glm::vec4, 4> warm_colors = {
            {
                {0.96f, 0.26f, 0.22f, 1.0f},
                {0.98f, 0.56f, 0.16f, 1.0f},
                {0.96f, 0.84f, 0.20f, 1.0f},
                {0.98f, 0.42f, 0.62f, 1.0f},
            }
        };
        range_ssbo_.set_data(warm_colors.data(), sizeof(warm_colors), 0);

        // Slice 1: populated via GPU-to-GPU copy_to() (cool palette)
        constexpr std::array<glm::vec4, 4> cool_colors = {
            {
                {0.16f, 0.86f, 0.78f, 1.0f},
                {0.20f, 0.62f, 0.98f, 1.0f},
                {0.48f, 0.36f, 0.96f, 1.0f},
                {0.78f, 0.30f, 0.92f, 1.0f},
            }
        };
        const Buffer cool_src(sizeof(cool_colors), cool_colors.data(), BufferUsage::Static);
        cool_src.copy_to(range_ssbo_, sizeof(cool_colors), 0, ssbo_stride_);

        // Verify GPU copy via get_data()
        std::array<glm::vec4, 4> cool_verify = {};
        range_ssbo_.get_data(cool_verify.data(), sizeof(cool_verify), ssbo_stride_);
        CORE_ASSERT(cool_verify == cool_colors, "SSBO copy_to verification failed");

        CORE_INFO("BufferVertexArrayTestLayer initialized (ubo_stride={}, ssbo_stride={})", ubo_stride_, ssbo_stride_);
    }

    void on_render(SystemContext& context, const float dt) override {
        const uint32_t w = context.window.width();
        const uint32_t h = context.window.height();
        if (w == 0 || h == 0) return;

        time_ += dt;
        auto& ctx = context.render_context;
        ScopedDebugGroup frame_group(ctx, "BufferVertexArrayTestLayer");

        ctx.bind_default_framebuffer();
        ctx.set_viewport(w, h);
        ctx.apply_state(RenderState{
            .depth_test  = false,
            .depth_write = false,
            .blend_mode  = BlendMode::None,
            .cull_mode   = CullMode::None
        });

        // -----------------------------------------------------------------
        // Pass 1: Bufferless Fullscreen Triangle (VertexArray::create_empty)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "1. Bufferless Fullscreen Triangle");
            bg_shader_.bind();
            bg_shader_.set_float("u_Time", time_);
            empty_vao_.bind();
            ctx.draw_arrays(3);
        }

        // -----------------------------------------------------------------
        // Pass 2: Multi-Stream Instanced Draw + Persistent Ring Buffer
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "2. Multi-Stream Instanced + Persistent Buffer");

            const float aspect = static_cast<float>(w) / static_cast<float>(h);
            const size_t slot_bytes = INSTANCE_COUNT * sizeof(InstanceData);
            const size_t byte_off = ring_index_ * slot_bytes;
            auto* dst = reinterpret_cast<InstanceData*>(static_cast<uint8_t*>(instance_vbo_.mapped_data()) + byte_off);

            constexpr std::array<glm::vec4, INSTANCE_COUNT> palette = {
                {
                    {0.95f, 0.32f, 0.32f, 1.0f},
                    {0.96f, 0.62f, 0.20f, 1.0f},
                    {0.94f, 0.86f, 0.24f, 1.0f},
                    {0.34f, 0.88f, 0.44f, 1.0f},
                    {0.20f, 0.84f, 0.82f, 1.0f},
                    {0.26f, 0.58f, 0.98f, 1.0f},
                    {0.58f, 0.38f, 0.96f, 1.0f},
                    {0.90f, 0.36f, 0.78f, 1.0f},
                }
            };

            for (uint32_t i = 0; i < INSTANCE_COUNT; ++i) {
                const uint32_t col = i % 4;
                const uint32_t row = i / 4;

                const float cx = -0.66f + static_cast<float>(col) * 0.44f;
                const float cy = 0.66f - static_cast<float>(row) * 0.42f;
                const float angle = time_ * (row == 0 ? 0.9f : -0.9f) + static_cast<float>(i) * 0.4f;
                const float scale = 0.26f + 0.03f * std::sin(time_ * 2.5f + static_cast<float>(i));

                glm::mat4 model(1.0f);
                model = glm::translate(model, {cx, cy, 0.0f});
                model = glm::scale(model, {1.0f / aspect, 1.0f, 1.0f});
                model = glm::rotate(model, angle, {0.0f, 0.0f, 1.0f});
                model = glm::scale(model, {scale, scale, 1.0f});

                dst[i] = InstanceData{
                    .transform  = model,
                    .color      = palette[i],
                    .pattern_id = i,
                    .extra      = {0u, i, i * 2u}
                };
            }

            instanced_shader_.bind();
            instanced_vao_.bind();
            instanced_vao_.bind_vertex_buffer(instance_vbo_, 2, byte_off);
            ctx.draw_indexed_instanced(6, INSTANCE_COUNT);

            ring_index_ = (ring_index_ + 1) % RING_SLOTS;
        }

        // -----------------------------------------------------------------
        // Pass 3: Buffer::bind_uniform_range() (Bottom-Left: 3 Stacked Bars)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "3. UBO Range Bindings");
            ubo_range_shader_.bind();
            simple_vao_.bind();

            for (size_t i = 0; i < 3; ++i) {
                range_ubo_.bind_uniform_range(0, i * ubo_stride_, sizeof(RangeBlock));
                ctx.draw_indexed(6);
            }
        }

        // -----------------------------------------------------------------
        // Pass 4: Buffer::bind_storage_range() (Bottom-Right: 2 Palettes)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "4. SSBO Range Bindings");
            ssbo_range_shader_.bind();
            simple_vao_.bind();

            // Row 1: Slice 0 (warm palette via set_data)
            range_ssbo_.bind_storage_range(0, 0, 4 * sizeof(glm::vec4));
            ssbo_range_shader_.set_vec2("u_Origin", {0.17f, -0.38f});
            ssbo_range_shader_.set_vec2("u_Scale", {0.16f, 0.22f});
            ssbo_range_shader_.set_float("u_SpacingX", 0.22f);
            ctx.draw_indexed_instanced(6, 4);

            // Row 2: Slice 1 (cool palette populated via copy_to)
            range_ssbo_.bind_storage_range(0, ssbo_stride_, 4 * sizeof(glm::vec4));
            ssbo_range_shader_.set_vec2("u_Origin", {0.17f, -0.68f});
            ssbo_range_shader_.set_vec2("u_Scale", {0.16f, 0.22f});
            ssbo_range_shader_.set_float("u_SpacingX", 0.22f);
            ctx.draw_indexed_instanced(6, 4);
        }

        ctx.reset_state();
    }

    void on_detach(SystemContext& context) override {}

private:
    struct InstanceData {
        glm::mat4 transform{1.0f}; // 64 bytes
        glm::vec4 color{1.0f};     // 16 bytes
        uint32_t pattern_id{0};    // 4 bytes
        glm::uvec3 extra{0};       // 12 bytes
    };

    static_assert(sizeof(InstanceData) == 96, "InstanceData must be tightly packed to match BufferLayout");

    struct alignas(16) RangeBlock {
        glm::vec4 rect{0.0f}; // xy = center, zw = scale
        glm::vec4 color{1.0f};
    };

    static constexpr uint32_t INSTANCE_COUNT = 8;
    static constexpr size_t RING_SLOTS = 3;

    Shader bg_shader_;
    Shader instanced_shader_;
    Shader ubo_range_shader_;
    Shader ssbo_range_shader_;

    Buffer pos_vbo_;
    Buffer uv_vbo_;
    Buffer quad_ibo_;
    Buffer instance_vbo_;
    Buffer range_ubo_;
    Buffer range_ssbo_;

    VertexArray empty_vao_;
    VertexArray simple_vao_;
    VertexArray instanced_vao_;

    size_t ubo_stride_{0};
    size_t ssbo_stride_{0};
    size_t ring_index_{0};
    float time_{0.0f};
};
