//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <memory>

#include "render/pass/RenderPass.hpp"
#include "render/Buffer.hpp"
#include "render/Framebuffer.hpp"
#include "render/ShaderData.hpp"

namespace engine {
    class Shader;

    class ShadowPass final : public RenderPass {
    public:
        void init(RenderContext& context, ShaderLibrary& shaders) override;
        void execute(RenderFrameContext& frame) override;
        void shutdown() override;
        void on_settings_changed(const SceneRenderSettings& settings) override;

        [[nodiscard]] const Framebuffer* framebuffer() const noexcept { return shadow_fbo_.get(); }

    private:
        void compute_cascades(const RenderFrameContext& frame);

        std::unique_ptr<Buffer> shadow_ubo_;
        std::unique_ptr<Framebuffer> shadow_fbo_;
        std::shared_ptr<Shader> shadow_opaque_shader_;
        std::shared_ptr<Shader> shadow_masked_shader_;
        ShadowUniformData shadow_data_{};
    };
}