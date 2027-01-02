//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "render/pass/RenderPass.hpp"
#include "render/Framebuffer.hpp"

namespace engine {
    class Shader;

    class BloomPass final : public RenderPass {
    public:
        void init(RenderContext& context, ShaderLibrary& shaders) override;
        void execute(RenderFrameContext& frame) override;
        void shutdown() override;
        void on_resize(uint32_t width, uint32_t height) override;
        void on_settings_changed(const SceneRenderSettings& settings) override;

    private:
        static constexpr uint32_t BLOOM_MIP_COUNT = 5;

        void rebuild_mips(uint32_t width, uint32_t height);

        std::vector<Framebuffer> bloom_mips_;
        std::shared_ptr<Shader> downsample_shader_;
        std::shared_ptr<Shader> upsample_shader_;
        uint32_t width_{0};
        uint32_t height_{0};
        bool enabled_{true};
    };
}
