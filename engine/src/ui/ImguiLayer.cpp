//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "ui/ImguiLayer.hpp"

#include "ImguiSystem.hpp"
#include "core/Window.hpp"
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
            glClearColor(0.10f, 0.10f, 0.11f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }

        ImguiSystem::begin_frame();
        on_imgui_render(context, delta_time);
        ImguiSystem::end_frame();
    }

    void ImguiLayer::on_event(SystemContext& context, Event& event) {
        ImguiSystem::on_event(context, event);
    }
}
