//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "ui/ImguiLayer.hpp"

#include "ImguiSystem.hpp"
#include "core/Window.hpp"
#include "render/RenderContext.hpp"
// TODO
// #include "render/rhi/RenderContext.hpp"

namespace engine {
    void ImguiLayer::on_attach(SystemContext& context) {
        ImguiSystem::on_attach(context);
        s_font = static_cast<ImFont*>(ImguiSystem::s_font);
    }

    void ImguiLayer::on_detach(SystemContext& context) {
        ImguiSystem::on_detach();
    }

    void ImguiLayer::on_render(SystemContext& context, float delta_time) {
        // Only clear if explicitly requested (e.g. Editor UI root)
        // Overlays sitting on top of a 3D scene must not clear the backbuffer
        if (clear_depth_and_color_) {
            context.render_context.bind_default_framebuffer();
            context.render_context.clear(clear_color_.r, clear_color_.g, clear_color_.b, clear_color_.a);
        }

        ImguiSystem::begin_frame();
        on_imgui_render(context, delta_time);
        ImguiSystem::end_frame();

        context.render_context.reset_state();
    }

    void ImguiLayer::on_event(SystemContext& context, Event& event) {
        ImguiSystem::on_event(context, event);
    }
}
