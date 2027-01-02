//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/PostProcessPass.hpp"

#include <algorithm>

#include "render/Framebuffer.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/Texture.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void PostProcessPass::init(RenderContext& /*context*/, ShaderLibrary& shaders) {
        tonemap_shader_ = shaders.load("tonemap", "engine://shaders/tonemap.shader");
    }

    void PostProcessPass::shutdown() {
        tonemap_shader_.reset();
    }

    void PostProcessPass::execute(RenderFrameContext& frame) {
        if (!frame.hdr_fbo || !frame.hdr_fbo->valid() || !tonemap_shader_ || !tonemap_shader_->valid()) {
            return;
        }

        ScopedDebugGroup debug_group(frame.rc, "Tone Map + Gamma Pass");

        if (frame.output_fbo) {
            frame.output_fbo->bind();
        }
        else {
            frame.rc.bind_default_framebuffer();
            frame.rc.set_viewport(frame.output_width, frame.output_height);
        }

        frame.rc.apply_state(RenderState{
            .depth_test  = false,
            .depth_write = false,
            .blend_mode  = BlendMode::None,
            .cull_mode   = CullMode::None,
            .wireframe   = false
        });

        const auto& pp = frame.settings.post_process;
        const bool apply_bloom = pp.bloom_enabled && pp.bloom_intensity > 0.0f && frame.bloom_texture != nullptr;
        const Texture2D& bloom = apply_bloom ? *frame.bloom_texture : frame.white_texture;

        frame.hdr_fbo->color_attachment(0).bind(0);
        bloom.bind(1);

        tonemap_shader_->bind();
        tonemap_shader_->set_int("u_ToneMapMode", static_cast<int>(pp.tonemap));
        tonemap_shader_->set_float("u_Exposure", std::max(pp.exposure, 0.0f));
        tonemap_shader_->set_float("u_Gamma", std::max(pp.gamma, 0.1f));
        tonemap_shader_->set_float("u_BloomIntensity", apply_bloom ? pp.bloom_intensity : 0.0f);

        frame.fullscreen_vao.bind();
        frame.rc.draw_arrays(3);

        Shader::unbind();
        frame.rc.set_depth_test(true);
        frame.rc.set_depth_write(true);

        if (frame.output_fbo) {
            if (frame.output_fbo->has_depth_attachment() && frame.hdr_draw_target) {
                Framebuffer& depth_src = *frame.hdr_draw_target;
                if (depth_src.has_depth_attachment() &&
                    (frame.output_fbo->spec().samples == 1 ||
                     frame.output_fbo->spec().samples == depth_src.spec().samples)) {
                    depth_src.blit_to(*frame.output_fbo, ClearFlags::Depth);
                }
            }
            Framebuffer::unbind();
        }
    }
}