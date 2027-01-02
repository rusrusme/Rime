//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <memory>

#include "render/pass/RenderPass.hpp"

namespace engine {
    class Shader;

    class PostProcessPass final : public RenderPass {
    public:
        void init(RenderContext& context, ShaderLibrary& shaders) override;
        void execute(RenderFrameContext& frame) override;
        void shutdown() override;

    private:
        std::shared_ptr<Shader> tonemap_shader_;
    };
}