//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "ImguiPlatform.hpp"

#include <imgui_impl_glfw.h>

namespace engine::ui {
    bool init_platform_backend(void* window_handle) {
        if (!window_handle) return false;
        return ImGui_ImplGlfw_InitForOpenGL(static_cast<GLFWwindow*>(window_handle), true);
    }

    void shutdown_platform_backend() {
        ImGui_ImplGlfw_Shutdown();
    }

    void new_frame_platform_backend() {
        ImGui_ImplGlfw_NewFrame();
    }
}
