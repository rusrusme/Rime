//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "core/SystemContext.hpp"
#include "event/Event.hpp"

namespace engine {
    class ImguiSystem {
    public:
        static void on_attach(SystemContext& context, const char* glsl_version = "#version 450");
        static void on_detach();

        static void begin_frame();
        static void end_frame();

        static void on_event(SystemContext& context, Event& event);

    private:
        friend class ImguiLayer;

        inline static void* s_font = nullptr; // ImFont
    };
}
