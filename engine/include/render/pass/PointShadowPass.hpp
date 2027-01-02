//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "render/Buffer.hpp"
#include "render/ShaderData.hpp"
#include "render/pass/RenderPass.hpp"

namespace engine {
    class Shader;

    class PointShadowPass final : public RenderPass {
    public:
        void init(RenderContext& context, ShaderLibrary& shaders) override;
        void execute(RenderFrameContext& frame) override;
        void shutdown() override;
        void on_settings_changed(const SceneRenderSettings& settings) override;

        [[nodiscard]] uint32_t depth_texture_id() const noexcept { return depth_tex_; }
        [[nodiscard]] uint32_t resolution() const noexcept { return resolution_; }

    private:
        void rebuild_targets(uint32_t resolution);
        void release_targets();

        std::unique_ptr<Buffer> point_shadow_ubo_;
        std::shared_ptr<Shader> shadow_opaque_shader_;
        std::shared_ptr<Shader> shadow_masked_shader_;

        uint32_t fbo_{0};
        uint32_t depth_tex_{0};
        uint32_t resolution_{1024};

        PointShadowUniformData shadow_data_{};
        std::vector<const ShadowDrawCommand*> light_casters_;
    };
}