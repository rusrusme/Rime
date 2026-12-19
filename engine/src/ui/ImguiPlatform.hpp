//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

namespace engine {
    enum class GraphicsFramework;

    namespace ui {
        bool init_platform_backend(void* window_handle);
        void shutdown_platform_backend();
        void new_frame_platform_backend();
    }
}
