//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include "render/pass/RenderPass.hpp"

namespace engine {
    class TransparentPass final : public RenderPass {
    public:
        void init(RenderContext& context, ShaderLibrary& shaders) override {}
        void execute(RenderFrameContext& frame) override;
        void shutdown() override {}
    };
}