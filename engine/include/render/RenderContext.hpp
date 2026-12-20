//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>

namespace engine {
    class RenderContext {
    public:
        using ProcAddressFn = void* (*)(const char*);

        bool init(ProcAddressFn get_proc_address);
        void shutdown();

        void set_viewport(uint32_t width, uint32_t height) const;
        void clear(float r = 0.0f, float g = 0.0f, float b = 0.0f, float a = 1.0f) const;

        void draw_indexed(uint32_t index_count, uint32_t first_index = 0, int32_t vertex_offset = 0) const;
    };
}