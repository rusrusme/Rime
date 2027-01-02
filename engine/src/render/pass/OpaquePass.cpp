//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/OpaquePass.hpp"

#include <algorithm>
#include <cmath>

#include "render/Framebuffer.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void OpaquePass::execute(RenderFrameContext& frame) {
        if (!frame.hdr_draw_target || !frame.hdr_draw_target->valid()) {
            return;
        }

        // Bind and clear the linear HDR target unconditionally so Sky/Transparent
        // always render into a clean buffer even when opaque_queue is empty.
        frame.hdr_draw_target->bind();

        const float gamma = std::max(frame.settings.post_process.gamma, 1.0f);
        const auto& cc = frame.settings.clear_color;
        const float r = std::pow(std::max(cc.r, 0.0f), gamma);
        const float g = std::pow(std::max(cc.g, 0.0f), gamma);
        const float b = std::pow(std::max(cc.b, 0.0f), gamma);

        frame.hdr_draw_target->clear_color(0, r, g, b, cc.a);
        frame.hdr_draw_target->clear_depth(1.0f);

        if (frame.opaque_queue.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(frame.rc, "Opaque Pass");
        frame.rc.apply_state(RenderState{
            .depth_test  = true,
            .depth_write = true,
            .depth_func  = DepthFunc::Less,
            .blend_mode  = BlendMode::None,
            .wireframe   = frame.settings.wireframe
        });

        frame.mesh_vao.bind();
        frame.draw_queue(frame.opaque_queue);
        Shader::unbind();
    }
}