//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <string_view>

#include "render/RenderTypes.hpp"

namespace engine {
    class RenderContext {
    public:
        using ProcAddressFn = void* (*)(const char*);

        bool init(ProcAddressFn get_proc_address);
        void shutdown();

        [[nodiscard]] const GPUCapabilities& capabilities() const noexcept { return caps_; }

        // Resyncs cached pipeline state to OpenGL (call after ImGui or external GL usage)
        void invalidate_state_cache();
        void apply_state(const RenderState& state);

        // Framebuffer / Viewport / Scissor
        void bind_default_framebuffer();
        void set_viewport(uint32_t width, uint32_t height);
        void set_viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
        void set_scissor_test(bool enabled);
        void set_scissor_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height);

        void clear(float r          = 0.0f, float g = 0.0f, float b = 0.0f, float a = 1.0f,
                   ClearFlags flags = ClearFlags::ColorDepth,
                   float depth      = 1.0f, int32_t stencil = 0);

        // Granular cached state setters
        void set_depth_test(bool enabled);
        void set_depth_write(bool enabled);
        void set_depth_func(DepthFunc func);
        void set_blend_mode(BlendMode mode);
        void set_cull_mode(CullMode mode);
        void set_front_face(FrontFace face);
        void set_wireframe(bool enabled);
        void set_color_write(bool enabled);
        void set_srgb_framebuffer(bool enabled);
        void set_polygon_offset(bool enabled, float factor = 0.0f, float units = 0.0f);

        // Draw commands
        void draw_indexed(uint32_t index_count,
                          uint32_t first_index       = 0,
                          int32_t vertex_offset      = 0,
                          PrimitiveTopology topology = PrimitiveTopology::Triangles,
                          IndexType index_type       = IndexType::UInt32) const;

        void draw_indexed_instanced(uint32_t index_count,
                                    uint32_t instance_count,
                                    uint32_t first_index       = 0,
                                    int32_t vertex_offset      = 0,
                                    uint32_t base_instance     = 0,
                                    PrimitiveTopology topology = PrimitiveTopology::Triangles,
                                    IndexType index_type       = IndexType::UInt32) const;

        void draw_arrays(uint32_t vertex_count,
                         uint32_t first             = 0,
                         PrimitiveTopology topology = PrimitiveTopology::Triangles) const;

        void draw_arrays_instanced(uint32_t vertex_count,
                                   uint32_t instance_count,
                                   uint32_t first             = 0,
                                   uint32_t base_instance     = 0,
                                   PrimitiveTopology topology = PrimitiveTopology::Triangles) const;

        // Compute
        void dispatch_compute(uint32_t groups_x, uint32_t groups_y = 1, uint32_t groups_z = 1) const;
        void memory_barrier(MemoryBarrier barriers) const;

        // GPU debug markers (RenderDoc / Nsight)
        void push_debug_group(std::string_view label) const;
        void pop_debug_group() const;

    private:
        void apply_state_forced(const RenderState& state);

        GPUCapabilities caps_{};
        RenderState state_{};
        bool cache_valid_{false};
    };

    class ScopedDebugGroup {
    public:
        ScopedDebugGroup(const RenderContext& ctx, std::string_view label) : ctx_(ctx) {
            ctx_.push_debug_group(label);
        }

        ~ScopedDebugGroup() { ctx_.pop_debug_group(); }

        ScopedDebugGroup(const ScopedDebugGroup&)            = delete;
        ScopedDebugGroup& operator=(const ScopedDebugGroup&) = delete;

    private:
        const RenderContext& ctx_;
    };
}
