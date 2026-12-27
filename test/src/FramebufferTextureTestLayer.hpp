//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Buffer.hpp"
#include "render/BufferLayout.hpp"
#include "render/Framebuffer.hpp"
#include "render/RenderContext.hpp"
#include "render/Shader.hpp"
#include "render/Texture.hpp"
#include "render/VertexArray.hpp"

using namespace engine;

class FramebufferTextureTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        // 1. Offscreen solid/rotated shape shader (for 1x vs 4x MSAA & shadow blocker)
        shape_shader_ = Shader("Step2Shape", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;

            uniform vec3 u_Offset;
            uniform vec2 u_Scale;
            uniform float u_Angle;

            void main() {
                float c = cos(u_Angle);
                float s = sin(u_Angle);
                vec2 p = a_Pos.xy * u_Scale;
                vec2 rotated = vec2(p.x * c - p.y * s, p.x * s + p.y * c);
                gl_Position = vec4(rotated + u_Offset.xy, u_Offset.z, 1.0);
            }

            #frag
            uniform vec4 u_Color;
            out vec4 o_Color;
            void main() {
                o_Color = u_Color;
            }
        )");
        CORE_ASSERT(shape_shader_.valid(), "Step2Shape shader failed");

        // 2. MRT shader writing RGBA16F color (loc 0) + R32_UINT entity ID (loc 1)
        mrt_shader_ = Shader("Step2MRT", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;

            uniform vec3 u_Offset;
            uniform vec2 u_Scale;

            void main() {
                vec2 p = a_Pos.xy * u_Scale + u_Offset.xy;
                gl_Position = vec4(p, u_Offset.z, 1.0);
            }

            #frag
            uniform vec4 u_Color;
            uniform int u_EntityID;

            layout(location = 0) out vec4 o_Color;
            layout(location = 1) out uint o_EntityID;

            void main() {
                o_Color    = u_Color;
                o_EntityID = uint(u_EntityID);
            }
        )");
        CORE_ASSERT(mrt_shader_.valid(), "Step2MRT shader failed");

        // 3. Textured quad display shader (supports explicit mip LOD)
        tex_shader_ = Shader("Step2Tex", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;

            out vec2 v_UV;

            void main() {
                v_UV = a_UV;
                gl_Position = vec4(a_Pos.xy * 2.0, 0.0, 1.0);
            }

            #frag
            in vec2 v_UV;
            layout(binding = 0) uniform sampler2D u_Tex;
            uniform float u_Lod;
            out vec4 o_Color;

            void main() {
                o_Color = textureLod(u_Tex, v_UV, u_Lod);
            }
        )");
        CORE_ASSERT(tex_shader_.valid(), "Step2Tex shader failed");

        // 4. R32_UINT visualization shader (maps entity IDs to distinct colors)
        uint_vis_shader_ = Shader("Step2UintVis", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;
            out vec2 v_UV;
            void main() {
                v_UV = a_UV;
                gl_Position = vec4(a_Pos.xy * 2.0, 0.0, 1.0);
            }

            #frag
            in vec2 v_UV;
            layout(binding = 0) uniform usampler2D u_IdTex;
            out vec4 o_Color;

            void main() {
                ivec2 size = textureSize(u_IdTex, 0);
                ivec2 coord = clamp(ivec2(v_UV * vec2(size)), ivec2(0), size - ivec2(1));
                uint id = texelFetch(u_IdTex, coord, 0).r;

                if      (id == 0u)   o_Color = vec4(0.08, 0.09, 0.11, 1.0);
                else if (id == 101u) o_Color = vec4(0.95, 0.30, 0.30, 1.0);
                else if (id == 202u) o_Color = vec4(0.25, 0.90, 0.45, 1.0);
                else if (id == 303u) o_Color = vec4(0.25, 0.55, 0.98, 1.0);
                else                 o_Color = vec4(1.0, 0.0, 1.0, 1.0);
            }
        )");
        CORE_ASSERT(uint_vis_shader_.valid(), "Step2UintVis shader failed");

        // 5. Raw Depth32F visualization shader
        depth_vis_shader_ = Shader("Step2DepthVis", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;
            out vec2 v_UV;
            void main() {
                v_UV = a_UV;
                gl_Position = vec4(a_Pos.xy * 2.0, 0.0, 1.0);
            }

            #frag
            in vec2 v_UV;
            layout(binding = 0) uniform sampler2D u_DepthTex;
            out vec4 o_Color;

            void main() {
                float d = texture(u_DepthTex, v_UV).r;
                // Invert so closer objects appear brighter
                float v = 1.0 - d;
                o_Color = vec4(v * 0.6 + 0.1, v * 0.8 + 0.1, v + 0.15, 1.0);
            }
        )");
        CORE_ASSERT(depth_vis_shader_.valid(), "Step2DepthVis shader failed");

        // 6. Hardware PCF shadow-compare shader (samples UV in [-0.25, 1.25] to test border = 1.0)
        shadow_vis_shader_ = Shader("Step2ShadowVis", R"(
            #vert
            layout(location = 0) in vec3 a_Pos;
            layout(location = 1) in vec2 a_UV;
            out vec2 v_UV;
            void main() {
                v_UV = a_UV;
                gl_Position = vec4(a_Pos.xy * 2.0, 0.0, 1.0);
            }

            #frag
            in vec2 v_UV;
            layout(binding = 0) uniform sampler2DShadow u_ShadowMap;
            out vec4 o_Color;

            void main() {
                vec2 sample_uv = v_UV * 1.5 - 0.25;
                // Blocker sits at depth 0.5; ref = 0.6 -> inside blocker = 0.0 (shadow), outside/border = 1.0 (lit)
                float lit = texture(u_ShadowMap, vec3(sample_uv, 0.6));
                vec3 shadow_col = vec3(0.10, 0.12, 0.18);
                vec3 lit_col    = vec3(0.95, 0.90, 0.78);
                o_Color = vec4(mix(shadow_col, lit_col, lit), 1.0);
            }
        )");
        CORE_ASSERT(shadow_vis_shader_.valid(), "Step2ShadowVis shader failed");

        // 7. Compute imageStore shader writing animated RGBA16F stripes
        compute_image_shader_ = Shader("Step2ComputeImage", R"(
            #comp
            layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

            layout(rgba16f, binding = 0) uniform writeonly image2D u_OutImage;
            uniform float u_Time;

            void main() {
                ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
                ivec2 size  = imageSize(u_OutImage);
                if (pixel.x >= size.x || pixel.y >= size.y) return;

                vec2 uv = (vec2(pixel) + 0.5) / vec2(size);
                float check = step(0.0, sin((uv.x * 16.0 + u_Time) * 3.14159) * sin((uv.y * 16.0 - u_Time * 0.5) * 3.14159));
                vec3 c1 = vec3(0.12, 0.75, 0.88);
                vec3 c2 = vec3(0.95, 0.38, 0.20);
                imageStore(u_OutImage, pixel, vec4(mix(c1, c2, check), 1.0));
            }
        )");
        CORE_ASSERT(compute_image_shader_.valid(), "Step2ComputeImage shader failed");

        // Shared unit quad mesh (pos + uv)
        constexpr float quad_vertices[] = {
            -0.5f, -0.5f, 0.0f, 0.0f, 0.0f,
            0.5f, -0.5f, 0.0f, 1.0f, 0.0f,
            0.5f, 0.5f, 0.0f, 1.0f, 1.0f,
            -0.5f, 0.5f, 0.0f, 0.0f, 1.0f,
        };
        constexpr uint32_t quad_indices[] = {0, 1, 2, 2, 3, 0};

        quad_vbo_ = Buffer(sizeof(quad_vertices), quad_vertices, BufferUsage::Static);
        quad_ibo_ = Buffer(sizeof(quad_indices), quad_indices, BufferUsage::Static);

        const BufferLayout layout = {
            {ShaderDataType::Float3, "a_Pos"},
            {ShaderDataType::Float2, "a_UV"}
        };
        vao_ = VertexArray(layout);
        vao_.bind_vertex_buffer(quad_vbo_);
        vao_.bind_index_buffer(quad_ibo_);

        // -----------------------------------------------------------------
        // Framebuffers
        // -----------------------------------------------------------------
        // Low-res 128x128 FBOs so 1x vs 4x MSAA edges are unmistakably clear
        no_msaa_fbo_ = Framebuffer({
            .width       = 128,
            .height      = 128,
            .samples     = 1,
            .attachments = {TextureFormat::RGBA8, TextureFormat::Depth24Stencil8}
        });
        msaa_fbo_ = Framebuffer({
            .width       = 128,
            .height      = 128,
            .samples     = 4,
            .attachments = {TextureFormat::RGBA8, TextureFormat::Depth24Stencil8}
        });
        resolve_fbo_ = Framebuffer({
            .width       = 128,
            .height      = 128,
            .samples     = 1,
            .attachments = {TextureFormat::RGBA8}
        });
        CORE_ASSERT(no_msaa_fbo_.valid() && msaa_fbo_.valid() && resolve_fbo_.valid(), "MSAA FBO setup failed");
        CORE_ASSERT(msaa_fbo_.color_attachment(0).is_multisampled(), "Expected multisampled color attachment");

        // MRT FBO: RGBA16F + R32_UINT + Depth32F
        mrt_fbo_ = Framebuffer({
            .width       = 256,
            .height      = 256,
            .samples     = 1,
            .attachments = {TextureFormat::RGBA16F, TextureFormat::R32_UINT, TextureFormat::Depth32F}
        });
        CORE_ASSERT(mrt_fbo_.valid() && mrt_fbo_.color_attachment_count() == 2 && mrt_fbo_.has_depth_attachment(),
                    "MRT FBO setup failed");

        // Depth-only shadow FBO with hardware PCF depth_compare enabled
        shadow_fbo_ = Framebuffer({
            .width         = 128,
            .height        = 128,
            .samples       = 1,
            .depth_compare = true,
            .attachments   = {TextureFormat::Depth32F}
        });
        CORE_ASSERT(shadow_fbo_.valid() && shadow_fbo_.color_attachment_count() == 0 && shadow_fbo_.has_depth_attachment(),
                    "Shadow FBO setup failed");

        // -----------------------------------------------------------------
        // Standalone Textures (Compute Image + set_sub_data)
        // -----------------------------------------------------------------
        compute_tex_ = Texture2D(TextureSpec{
            .width            = 256,
            .height           = 256,
            .format           = TextureFormat::RGBA16F,
            .min_filter       = TextureFilter::Linear,
            .mag_filter       = TextureFilter::Linear,
            .wrap_s           = TextureWrap::ClampToEdge,
            .wrap_t           = TextureWrap::ClampToEdge,
            .generate_mipmaps = true
        });
        CORE_ASSERT(compute_tex_.valid() && compute_tex_.mip_levels() == 9, "Compute texture mip count mismatch");

        // Create 64x64 dark slate texture, then patch two nested squares via set_sub_data()
        std::vector<uint8_t> base_pixels(64 * 64 * 4);
        for (size_t i = 0; i < 64 * 64; ++i) {
            base_pixels[i * 4 + 0] = 35;
            base_pixels[i * 4 + 1] = 40;
            base_pixels[i * 4 + 2] = 52;
            base_pixels[i * 4 + 3] = 255;
        }
        patch_tex_ = Texture2D(TextureSpec{
                                   .width            = 64,
                                   .height           = 64,
                                   .format           = TextureFormat::RGBA8,
                                   .min_filter       = TextureFilter::Nearest,
                                   .mag_filter       = TextureFilter::Nearest,
                                   .wrap_s           = TextureWrap::ClampToEdge,
                                   .wrap_t           = TextureWrap::ClampToEdge,
                                   .generate_mipmaps = false
                               }, base_pixels.data(), base_pixels.size());

        std::vector<uint8_t> mid_patch(32 * 32 * 4);
        for (size_t i = 0; i < 32 * 32; ++i) {
            mid_patch[i * 4 + 0] = 240;
            mid_patch[i * 4 + 1] = 140;
            mid_patch[i * 4 + 2] = 35;
            mid_patch[i * 4 + 3] = 255;
        }
        patch_tex_.set_sub_data(16, 16, 32, 32, mid_patch.data(), mid_patch.size());

        std::vector<uint8_t> inner_patch(16 * 16 * 4);
        for (size_t i = 0; i < 16 * 16; ++i) {
            inner_patch[i * 4 + 0] = 245;
            inner_patch[i * 4 + 1] = 245;
            inner_patch[i * 4 + 2] = 250;
            inner_patch[i * 4 + 3] = 255;
        }
        patch_tex_.set_sub_data(24, 24, 16, 16, inner_patch.data(), inner_patch.size());

        CORE_INFO("FramebufferTextureTestLayer initialized");
    }

    void on_render(SystemContext& context, const float dt) override {
        const uint32_t w = context.window.width();
        const uint32_t h = context.window.height();
        if (w == 0 || h == 0) return;

        time_     += dt;
        auto& ctx = context.render_context;
        ScopedDebugGroup frame_group(ctx, "FramebufferTextureTestLayer");

        vao_.bind();

        // -----------------------------------------------------------------
        // Pass 1: 1x vs 4x MSAA Offscreen Render + blit_to() Resolve
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "1. MSAA Render & Resolve");
            ctx.apply_state(RenderState{
                .depth_test  = true,
                .depth_write = true,
                .blend_mode  = BlendMode::None,
                .cull_mode   = CullMode::None
            });

            auto render_spinning_cross = [&](const Framebuffer& fbo) {
                fbo.bind();
                fbo.clear_color(0, 0.08f, 0.10f, 0.14f, 1.0f);
                fbo.clear_depth_stencil(1.0f, 0);

                shape_shader_.bind();
                shape_shader_.set_vec3("u_Offset", {0.0f, 0.0f, 0.0f});
                shape_shader_.set_vec4("u_Color", {0.20f, 0.90f, 0.95f, 1.0f});

                shape_shader_.set_vec2("u_Scale", {1.35f, 0.14f});
                shape_shader_.set_float("u_Angle", time_ * 0.45f);
                ctx.draw_indexed(6);

                shape_shader_.set_vec2("u_Scale", {0.14f, 1.35f});
                shape_shader_.set_float("u_Angle", time_ * 0.45f);
                ctx.draw_indexed(6);
            };

            render_spinning_cross(no_msaa_fbo_);
            render_spinning_cross(msaa_fbo_);
            Framebuffer::unbind();

            msaa_fbo_.blit_to(resolve_fbo_, ClearFlags::Color);
        }

        // -----------------------------------------------------------------
        // Pass 2: MRT (RGBA16F + R32_UINT + Depth32F) + Picking Readback
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "2. MRT + R32_UINT Readback");
            ctx.apply_state(RenderState{
                .depth_test  = true,
                .depth_write = true,
                .depth_func  = DepthFunc::Less,
                .blend_mode  = BlendMode::None,
                .cull_mode   = CullMode::None
            });

            mrt_fbo_.bind();
            mrt_fbo_.clear_color(0, 0.06f, 0.07f, 0.09f, 1.0f);
            mrt_fbo_.clear_color_uint(1, 0);
            mrt_fbo_.clear_depth(1.0f);

            mrt_shader_.bind();

            // Left quad (ID 101, mid depth z=0.4)
            mrt_shader_.set_vec3("u_Offset", {-0.45f, 0.0f, 0.4f});
            mrt_shader_.set_vec2("u_Scale", {0.55f, 0.70f});
            mrt_shader_.set_vec4("u_Color", {0.95f, 0.30f, 0.30f, 1.0f});
            mrt_shader_.set_int("u_EntityID", 101);
            ctx.draw_indexed(6);

            // Center quad (ID 202, closest z=0.2 -> wins overlap!)
            mrt_shader_.set_vec3("u_Offset", {0.0f, 0.0f, 0.2f});
            mrt_shader_.set_vec2("u_Scale", {0.55f, 0.70f});
            mrt_shader_.set_vec4("u_Color", {0.25f, 0.90f, 0.45f, 1.0f});
            mrt_shader_.set_int("u_EntityID", 202);
            ctx.draw_indexed(6);

            // Right quad (ID 303, farthest z=0.6)
            mrt_shader_.set_vec3("u_Offset", {0.45f, 0.0f, 0.6f});
            mrt_shader_.set_vec2("u_Scale", {0.55f, 0.70f});
            mrt_shader_.set_vec4("u_Color", {0.25f, 0.55f, 0.98f, 1.0f});
            mrt_shader_.set_int("u_EntityID", 303);
            ctx.draw_indexed(6);

            Framebuffer::unbind();

            if (!readback_verified_) {
                const uint32_t bg      = mrt_fbo_.read_pixel_uint(1, 10, 10);
                const uint32_t id1     = mrt_fbo_.read_pixel_uint(1, 70, 128);
                const uint32_t id2     = mrt_fbo_.read_pixel_uint(1, 128, 128);
                const uint32_t id3     = mrt_fbo_.read_pixel_uint(1, 185, 128);
                const uint32_t overlap = mrt_fbo_.read_pixel_uint(1, 99, 128); // Quad 1 & 2 overlap; z=0.2 wins

                CORE_ASSERT(bg == 0, "Expected background picking ID 0");
                CORE_ASSERT(id1 == 101, "Expected left quad picking ID 101");
                CORE_ASSERT(id2 == 202, "Expected center quad picking ID 202");
                CORE_ASSERT(id3 == 303, "Expected right quad picking ID 303");
                CORE_ASSERT(overlap == 202, "Expected closer quad (ID 202) to win depth overlap");

                CORE_INFO("R32_UINT picking readback passed (bg={}, id1={}, id2={}, id3={}, overlap={})",
                          bg, id1, id2, id3, overlap);
                readback_verified_ = true;
            }
        }

        // -----------------------------------------------------------------
        // Pass 3: Depth-Only Shadow FBO (depth_compare = true)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "3. Depth-Only Shadow Pass");
            ctx.apply_state(RenderState{
                .depth_test  = true,
                .depth_write = true,
                .depth_func  = DepthFunc::Less,
                .blend_mode  = BlendMode::None,
                .cull_mode   = CullMode::None,
                .color_write = false
            });

            shadow_fbo_.bind();
            shadow_fbo_.clear_depth(1.0f);

            shape_shader_.bind();
            shape_shader_.set_vec3("u_Offset", {0.0f, 0.0f, 0.0f}); // NDC z=0 -> depth 0.5
            shape_shader_.set_vec2("u_Scale", {0.95f, 0.95f});
            shape_shader_.set_float("u_Angle", -time_ * 0.55f);
            shape_shader_.set_vec4("u_Color", {1.0f, 1.0f, 1.0f, 1.0f});
            ctx.draw_indexed(6);

            Framebuffer::unbind();
            ctx.set_color_write(true);
        }

        // -----------------------------------------------------------------
        // Pass 4: Compute Image Load/Store + generate_mipmaps()
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "4. Compute Image + Mipmaps");
            compute_tex_.bind_image(0, ImageAccess::WriteOnly, 0);
            compute_image_shader_.bind();
            compute_image_shader_.set_float("u_Time", time_);
            ctx.dispatch_compute(compute_tex_.width() / 16, compute_tex_.height() / 16, 1);
            ctx.memory_barrier(MemoryBarrier::ShaderImageAccess | MemoryBarrier::TextureFetch);
            compute_tex_.generate_mipmaps();
        }

        // -----------------------------------------------------------------
        // Pass 5: Composite 2x2 Grid onto Backbuffer (Zero Raw GL!)
        // -----------------------------------------------------------------
        {
            ScopedDebugGroup dbg(ctx, "5. Composite Display");
            ctx.bind_default_framebuffer();
            ctx.set_viewport(w, h);
            ctx.apply_state(RenderState{
                .depth_test  = false,
                .depth_write = false,
                .blend_mode  = BlendMode::None,
                .cull_mode   = CullMode::None
            });
            ctx.clear(0.03f, 0.03f, 0.04f, 1.0f, ClearFlags::Color);

            const uint32_t pad = 6;
            const uint32_t hw  = w / 2;
            const uint32_t hh  = h / 2;
            const uint32_t qw  = w / 4;

            auto draw_tex_tile = [&](const uint32_t x, const uint32_t y, const uint32_t tw, const uint32_t th,
                                     const Texture2D& tex, const float lod = 0.0f) {
                if (tw <= pad * 2 || th <= pad * 2) return;
                ctx.set_viewport(x + pad, y + pad, tw - pad * 2, th - pad * 2);
                tex_shader_.bind();
                tex_shader_.set_float("u_Lod", lod);
                tex.bind(0);
                ctx.draw_indexed(6);
            };

            // Top-Left: [1x No-MSAA] | [4x MSAA Resolved]
            draw_tex_tile(0, hh, qw, hh, no_msaa_fbo_.color_attachment(0));
            draw_tex_tile(qw, hh, qw, hh, resolve_fbo_.color_attachment(0));

            // Top-Right: [MRT RGBA16F Color] | [MRT R32_UINT ID Visualization]
            draw_tex_tile(hw, hh, qw, hh, mrt_fbo_.color_attachment(0));
            if (qw > pad * 2 && hh > pad * 2) {
                ctx.set_viewport(hw + qw + pad, hh + pad, qw - pad * 2, hh - pad * 2);
                uint_vis_shader_.bind();
                mrt_fbo_.color_attachment(1).bind(0);
                ctx.draw_indexed(6);
            }

            // Bottom-Left: [Raw Depth32F] | [Hardware PCF sampler2DShadow + Border]
            if (qw > pad * 2 && hh > pad * 2) {
                ctx.set_viewport(pad, pad, qw - pad * 2, hh - pad * 2);
                depth_vis_shader_.bind();
                mrt_fbo_.depth_attachment().bind(0);
                ctx.draw_indexed(6);

                ctx.set_viewport(qw + pad, pad, qw - pad * 2, hh - pad * 2);
                shadow_vis_shader_.bind();
                shadow_fbo_.depth_attachment().bind(0);
                ctx.draw_indexed(6);
            }

            // Bottom-Right: [Compute Image Mip 0] | [Compute Image Mip 3.5 (top) + set_sub_data Patch (bottom)]
            draw_tex_tile(hw, 0, qw, hh, compute_tex_, 0.0f);
            draw_tex_tile(hw + qw, hh / 2, qw, hh / 2, compute_tex_, 3.5f);
            draw_tex_tile(hw + qw, 0, qw, hh / 2, patch_tex_, 0.0f);
        }

        ctx.reset_state();
    }

    void on_detach(SystemContext& context) override {}

private:
    Shader shape_shader_;
    Shader mrt_shader_;
    Shader tex_shader_;
    Shader uint_vis_shader_;
    Shader depth_vis_shader_;
    Shader shadow_vis_shader_;
    Shader compute_image_shader_;

    Buffer quad_vbo_;
    Buffer quad_ibo_;
    VertexArray vao_;

    Framebuffer no_msaa_fbo_;
    Framebuffer msaa_fbo_;
    Framebuffer resolve_fbo_;
    Framebuffer mrt_fbo_;
    Framebuffer shadow_fbo_;

    Texture2D compute_tex_;
    Texture2D patch_tex_;

    float time_{0.0f};
    bool readback_verified_{false};
};
