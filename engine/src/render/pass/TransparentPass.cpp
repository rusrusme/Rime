//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/TransparentPass.hpp"

#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void TransparentPass::execute(RenderFrameContext& frame) {
        if (frame.transparent_queue.empty()) {
            return;
        }

        ScopedDebugGroup debug_group(frame.rc, "Transparent Pass");
        frame.rc.apply_state(RenderState{
            .depth_test  = true,
            .depth_write = false,
            .depth_func  = DepthFunc::Less,
            .blend_mode  = BlendMode::Alpha,
            .wireframe   = frame.settings.wireframe
        });

        frame.mesh_vao.bind();
        frame.draw_queue(frame.transparent_queue);
        Shader::unbind();
    }
}