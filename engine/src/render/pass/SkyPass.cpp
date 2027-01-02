//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/SkyPass.hpp"

#include <glm/glm.hpp>

#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void SkyPass::init(RenderContext& /*context*/, ShaderLibrary& shaders) {
        sky_shader_ = shaders.load("sky", "engine://shaders/sky.shader");
    }

    void SkyPass::shutdown() {
        sky_shader_.reset();
    }

    void SkyPass::execute(RenderFrameContext& frame) {
        if (frame.active_sky.mode == SkyMode::None || !sky_shader_ || !sky_shader_->valid()) {
            return;
        }

        ScopedDebugGroup debug_group(frame.rc, "Sky Pass");
        frame.rc.apply_state(RenderState{
            .depth_test  = true,
            .depth_write = false,
            .depth_func  = DepthFunc::LessEqual,
            .blend_mode  = BlendMode::None,
            .cull_mode   = CullMode::None,
            .wireframe   = false
        });

        const glm::mat4 rot_view = glm::mat4(glm::mat3(frame.camera_view));
        const glm::mat4 inv_sky_view_proj = glm::inverse(frame.camera_projection * rot_view);

        sky_shader_->bind();
        sky_shader_->set_mat4("u_InvSkyViewProj", inv_sky_view_proj);

        frame.fullscreen_vao.bind();
        frame.rc.draw_arrays(3);

        Shader::unbind();
    }
}