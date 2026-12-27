//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "scene/ViewportGrid.hpp"

#include "asset/AssetManager.hpp"
#include "core/Log.hpp"
#include "render/RenderContext.hpp"
#include "render/ShaderLibrary.hpp"

namespace editor {
    void ViewportGrid::init(SystemContext& context) {
        if (initialized_) return;

        grid_shader_ = context.assets.get<Shader>("editor://shaders/grid.shader");
        if (!grid_shader_ || !grid_shader_->valid()) {
            CORE_ERROR("[ViewportGrid] Failed to load grid shader");
            return;
        }

        grid_ubo_ = Buffer(sizeof(GridUniformData), nullptr, BufferUsage::Dynamic);
        if (!grid_ubo_.valid()) {
            CORE_ERROR("[ViewportGrid] Failed to create grid uniform buffer");
            return;
        }

        empty_vao_ = VertexArray::create_empty();
        if (!empty_vao_.valid()) {
            CORE_ERROR("[ViewportGrid] Failed to create empty vertex array");
            return;
        }

        initialized_ = true;
    }

    void ViewportGrid::render(SystemContext& context, const Camera& camera, Framebuffer* target_framebuffer) {
        if (!initialized_ || !grid_shader_ || !grid_shader_->valid()) return;

        GridUniformData ubo_data;
        ubo_data.view            = camera.view();
        ubo_data.projection      = camera.projection();
        ubo_data.inv_view        = glm::inverse(camera.view());
        ubo_data.inv_projection  = glm::inverse(camera.projection());
        ubo_data.camera_position = glm::vec4(camera.position(), camera.distance());
        ubo_data.near_clip       = camera.near_clip();
        ubo_data.far_clip        = camera.far_clip();
        ubo_data.grid_scale      = scale_;
        ubo_data.fade_distance   = fade_distance_;

        grid_ubo_.set_data(&ubo_data, sizeof(GridUniformData));

        auto& rc = context.render_context;
        ScopedDebugGroup debug_group(rc, "Viewport Grid");

        if (target_framebuffer) {
            target_framebuffer->bind();
        }
        else {
            rc.bind_default_framebuffer();
        }

        rc.apply_state(RenderState{
                           .depth_test  = true,
                           .depth_write = false,
                           .depth_func  = DepthFunc::Less,
                           .blend_mode  = BlendMode::Alpha,
                           .cull_mode   = CullMode::None
                       });

        grid_shader_->bind();
        grid_ubo_.bind_uniform(kGridUboBinding);
        empty_vao_.bind();

        rc.draw_arrays(6);

        Shader::unbind();
        rc.set_blend_mode(BlendMode::None);
        rc.set_cull_mode(CullMode::Back);
        rc.set_depth_write(true);

        if (target_framebuffer) {
            Framebuffer::unbind();
        }
    }
}
