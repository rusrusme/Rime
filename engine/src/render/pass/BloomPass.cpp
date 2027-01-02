//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/BloomPass.hpp"

#include <algorithm>
#include <glm/glm.hpp>

#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/Texture.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void BloomPass::init(RenderContext& /*context*/, ShaderLibrary& shaders) {
        downsample_shader_ = shaders.load("bloom_downsample", "engine://shaders/bloom.shader", {
                                              {.name = "BLOOM_DOWNSAMPLE", .value = ""}
                                          });
        upsample_shader_ = shaders.load("bloom_upsample", "engine://shaders/bloom.shader", {
                                            {.name = "BLOOM_UPSAMPLE", .value = ""}
                                        });
    }

    void BloomPass::shutdown() {
        upsample_shader_.reset();
        downsample_shader_.reset();
        bloom_mips_.clear();
        width_ = 0;
        height_ = 0;
    }

    void BloomPass::on_resize(const uint32_t width, const uint32_t height) {
        width_ = width;
        height_ = height;
        if (enabled_) {
            rebuild_mips(width, height);
        }
        else {
            bloom_mips_.clear();
        }
    }

    void BloomPass::on_settings_changed(const SceneRenderSettings& settings) {
        enabled_ = settings.post_process.bloom_enabled;
        if (!enabled_) {
            bloom_mips_.clear();
        }
        else if (bloom_mips_.empty() && width_ > 0 && height_ > 0) {
            rebuild_mips(width_, height_);
        }
    }

    void BloomPass::rebuild_mips(const uint32_t width, const uint32_t height) {
        bloom_mips_.clear();
        bloom_mips_.reserve(BLOOM_MIP_COUNT);

        uint32_t mip_w = width / 2;
        uint32_t mip_h = height / 2;

        for (uint32_t i = 0; i < BLOOM_MIP_COUNT; ++i) {
            if (mip_w < 2 || mip_h < 2) {
                break;
            }
            bloom_mips_.emplace_back(FramebufferSpec{
                .width       = mip_w,
                .height      = mip_h,
                .samples     = 1,
                .attachments = {TextureFormat::RGBA16F}
            });
            mip_w /= 2;
            mip_h /= 2;
        }
    }

    void BloomPass::execute(RenderFrameContext& frame) {
        frame.bloom_texture = nullptr;

        const auto& pp = frame.settings.post_process;
        if (!pp.bloom_enabled || pp.bloom_intensity <= 0.0f ||
            !downsample_shader_ || !downsample_shader_->valid() ||
            !upsample_shader_ || !upsample_shader_->valid() ||
            !frame.hdr_fbo || !frame.hdr_fbo->valid()) {
            return;
        }

        if (bloom_mips_.empty() || width_ != frame.hdr_width || height_ != frame.hdr_height) {
            width_ = frame.hdr_width;
            height_ = frame.hdr_height;
            rebuild_mips(width_, height_);
        }
        if (bloom_mips_.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(frame.rc, "Bloom Pass");
        frame.rc.apply_state(RenderState{
            .depth_test  = false,
            .depth_write = false,
            .blend_mode  = BlendMode::None,
            .cull_mode   = CullMode::None,
            .wireframe   = false
        });

        frame.fullscreen_vao.bind();

        downsample_shader_->bind();
        downsample_shader_->set_float("u_Threshold", std::max(pp.bloom_threshold, 0.0f));
        downsample_shader_->set_float("u_SoftKnee", std::clamp(pp.bloom_soft_knee, 0.0f, 1.0f));

        const Texture2D* src_tex = &frame.hdr_fbo->color_attachment(0);
        uint32_t src_w = frame.hdr_fbo->width();
        uint32_t src_h = frame.hdr_fbo->height();

        for (size_t i = 0; i < bloom_mips_.size(); ++i) {
            bloom_mips_[i].bind();
            src_tex->bind(0);

            downsample_shader_->set_vec2("u_SrcTexelSize", {1.0f / static_cast<float>(src_w), 1.0f / static_cast<float>(src_h)});
            downsample_shader_->set_int("u_FirstPass", i == 0 ? 1 : 0);
            frame.rc.draw_arrays(3);

            src_tex = &bloom_mips_[i].color_attachment(0);
            src_w = bloom_mips_[i].width();
            src_h = bloom_mips_[i].height();
        }

        if (bloom_mips_.size() > 1) {
            frame.rc.set_blend_mode(BlendMode::Additive);
            upsample_shader_->bind();

            const float aspect = static_cast<float>(frame.hdr_width) / static_cast<float>(std::max(frame.hdr_height, 1u));
            const float radius = std::max(pp.bloom_filter_radius, 0.0f);
            const glm::vec2 uv_r = {radius / std::max(aspect, 1e-4f), radius};
            upsample_shader_->set_vec2("u_FilterRadius", uv_r);

            for (size_t i = bloom_mips_.size() - 1; i > 0; --i) {
                bloom_mips_[i - 1].bind();
                bloom_mips_[i].color_attachment(0).bind(0);
                frame.rc.draw_arrays(3);
            }
        }

        Shader::unbind();
        frame.bloom_texture = &bloom_mips_[0].color_attachment(0);
    }
}