//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/RenderContext.hpp"

#include <glad/glad.h>

#include "core/Assertions.hpp"
#include "core/Log.hpp"

namespace engine {
    namespace {
        void APIENTRY gl_debug_callback(
            GLenum /*source*/, GLenum /*type*/, GLuint id, GLenum severity,
            GLsizei /*length*/, const GLchar* message, const void* /*user_param*/) {
            if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;

            switch (severity) {
                case GL_DEBUG_SEVERITY_HIGH: CORE_ERROR("[OpenGL] ({}) {}", id, message);
                    break;
                case GL_DEBUG_SEVERITY_MEDIUM: CORE_WARN("[OpenGL] ({}) {}", id, message);
                    break;
                default: CORE_TRACE("[OpenGL] ({}) {}", id, message);
                    break;
            }
        }

        GLenum to_gl_topology(const PrimitiveTopology topology) {
            switch (topology) {
                case PrimitiveTopology::Triangles: return GL_TRIANGLES;
                case PrimitiveTopology::Lines: return GL_LINES;
                case PrimitiveTopology::LineStrip: return GL_LINE_STRIP;
                case PrimitiveTopology::Points: return GL_POINTS;
            }
            return GL_TRIANGLES;
        }

        GLenum to_gl_index_type(const IndexType type) {
            return type == IndexType::UInt16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
        }

        size_t index_type_size(const IndexType type) {
            return type == IndexType::UInt16 ? sizeof(uint16_t) : sizeof(uint32_t);
        }

        GLenum to_gl_depth_func(const DepthFunc func) {
            switch (func) {
                case DepthFunc::Less: return GL_LESS;
                case DepthFunc::LessEqual: return GL_LEQUAL;
                case DepthFunc::Greater: return GL_GREATER;
                case DepthFunc::GreaterEqual: return GL_GEQUAL;
                case DepthFunc::Equal: return GL_EQUAL;
                case DepthFunc::NotEqual: return GL_NOTEQUAL;
                case DepthFunc::Always: return GL_ALWAYS;
                case DepthFunc::Never: return GL_NEVER;
            }
            return GL_LESS;
        }

        GLbitfield to_gl_barrier_bits(const MemoryBarrier barriers) {
            if (barriers == MemoryBarrier::All) return GL_ALL_BARRIER_BITS;

            GLbitfield bits = 0;
            if (has_flag(barriers, MemoryBarrier::ShaderStorage)) bits |= GL_SHADER_STORAGE_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::ShaderImageAccess)) bits |= GL_SHADER_IMAGE_ACCESS_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::TextureFetch)) bits |= GL_TEXTURE_FETCH_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::Uniform)) bits |= GL_UNIFORM_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::BufferUpdate)) bits |= GL_BUFFER_UPDATE_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::Framebuffer)) bits |= GL_FRAMEBUFFER_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::VertexAttrib)) bits |= GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::ElementArray)) bits |= GL_ELEMENT_ARRAY_BARRIER_BIT;
            if (has_flag(barriers, MemoryBarrier::Command)) bits |= GL_COMMAND_BARRIER_BIT;
            return bits;
        }
    }

    bool RenderContext::init(ProcAddressFn get_proc_address) {
        if (!gladLoadGLLoader(get_proc_address)) {
            CORE_CRITICAL("Failed to initialize GLAD");
            return false;
        }

        CORE_INFO("OpenGL Info:");
        CORE_INFO("  Vendor:   {}", reinterpret_cast<const char*>(glGetString(GL_VENDOR)));
        CORE_INFO("  Renderer: {}", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
        CORE_INFO("  Version:  {}", reinterpret_cast<const char*>(glGetString(GL_VERSION)));

        #if defined(DEBUG) || defined(_DEBUG)
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(gl_debug_callback, nullptr);
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
        #endif

        // Query device limits once
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &caps_.max_anisotropy);
        glGetIntegerv(GL_MAX_SAMPLES, &caps_.max_samples);
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &caps_.max_texture_units);
        glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &caps_.max_color_attachments);
        glGetIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &caps_.max_ubo_bindings);
        glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &caps_.max_ssbo_bindings);
        glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &caps_.ubo_offset_alignment);
        glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &caps_.max_compute_work_group_invocs);

        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
        glEnable(GL_MULTISAMPLE);

        apply_state_forced(RenderState{});
        return true;
    }

    void RenderContext::shutdown() {
        cache_valid_ = false;
    }

    void RenderContext::reset_state() {
        apply_state_forced(RenderState{});
    }

    void RenderContext::apply_state(const RenderState& state) {
        if (!cache_valid_) {
            apply_state_forced(state);
            return;
        }

        set_depth_test(state.depth_test);
        set_depth_write(state.depth_write);
        set_depth_func(state.depth_func);
        set_blend_mode(state.blend_mode);
        set_cull_mode(state.cull_mode);
        set_front_face(state.front_face);
        set_wireframe(state.wireframe);
        set_scissor_test(state.scissor_test);
        set_srgb_framebuffer(state.srgb_framebuffer);
        set_color_write(state.color_write);
        set_polygon_offset(state.polygon_offset, state.poly_factor, state.poly_units);
    }

    void RenderContext::apply_state_forced(const RenderState& state) {
        cache_valid_ = false;
        state_       = state;

        state.depth_test ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
        glDepthMask(state.depth_write ? GL_TRUE : GL_FALSE);
        glDepthFunc(to_gl_depth_func(state.depth_func));

        // Force blend/cull/etc. through setters with cache invalidated
        set_blend_mode(state.blend_mode);
        set_cull_mode(state.cull_mode);
        glFrontFace(state.front_face == FrontFace::Clockwise ? GL_CW : GL_CCW);
        glPolygonMode(GL_FRONT_AND_BACK, state.wireframe ? GL_LINE : GL_FILL);
        state.scissor_test ? glEnable(GL_SCISSOR_TEST) : glDisable(GL_SCISSOR_TEST);
        state.srgb_framebuffer ? glEnable(GL_FRAMEBUFFER_SRGB) : glDisable(GL_FRAMEBUFFER_SRGB);

        const GLboolean cw = state.color_write ? GL_TRUE : GL_FALSE;
        glColorMask(cw, cw, cw, cw);

        if (state.polygon_offset) {
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(state.poly_factor, state.poly_units);
        }
        else {
            glDisable(GL_POLYGON_OFFSET_FILL);
        }

        state_       = state;
        cache_valid_ = true;
    }

    void RenderContext::bind_default_framebuffer() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void RenderContext::set_viewport(const uint32_t width, const uint32_t height) {
        set_viewport(0, 0, width, height);
    }

    void RenderContext::set_viewport(const uint32_t x, const uint32_t y,
                                     const uint32_t width, const uint32_t height) {
        if (width == 0 || height == 0) return;
        glViewport(static_cast<GLint>(x), static_cast<GLint>(y),
                   static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void RenderContext::set_scissor_test(const bool enabled) {
        if (cache_valid_ && state_.scissor_test == enabled) return;
        enabled ? glEnable(GL_SCISSOR_TEST) : glDisable(GL_SCISSOR_TEST);
        state_.scissor_test = enabled;
    }

    void RenderContext::set_scissor_rect(const uint32_t x, const uint32_t y,
                                         const uint32_t width, const uint32_t height) {
        glScissor(static_cast<GLint>(x), static_cast<GLint>(y),
                  static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void RenderContext::clear(const float r, const float g, const float b, const float a,
                              const ClearFlags flags, const float depth, const int32_t stencil) {
        if (flags == ClearFlags::None) return;

        GLbitfield mask = 0;

        // Ensure write masks are enabled for buffers being cleared, then restore if needed
        const bool need_color       = has_flag(flags, ClearFlags::Color);
        const bool need_depth       = has_flag(flags, ClearFlags::Depth);
        const bool prev_color_write = state_.color_write;
        const bool prev_depth_write = state_.depth_write;

        if (need_color) {
            if (!cache_valid_ || !prev_color_write) set_color_write(true);
            glClearColor(r, g, b, a);
            mask |= GL_COLOR_BUFFER_BIT;
        }
        if (need_depth) {
            if (!cache_valid_ || !prev_depth_write) set_depth_write(true);
            glClearDepthf(depth);
            mask |= GL_DEPTH_BUFFER_BIT;
        }
        if (has_flag(flags, ClearFlags::Stencil)) {
            glClearStencil(stencil);
            mask |= GL_STENCIL_BUFFER_BIT;
        }

        glClear(mask);

        if (need_color && !prev_color_write) set_color_write(false);
        if (need_depth && !prev_depth_write) set_depth_write(false);
    }

    void RenderContext::set_depth_test(const bool enabled) {
        if (cache_valid_ && state_.depth_test == enabled) return;
        enabled ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
        state_.depth_test = enabled;
    }

    void RenderContext::set_depth_write(const bool enabled) {
        if (cache_valid_ && state_.depth_write == enabled) return;
        glDepthMask(enabled ? GL_TRUE : GL_FALSE);
        state_.depth_write = enabled;
    }

    void RenderContext::set_depth_func(const DepthFunc func) {
        if (cache_valid_ && state_.depth_func == func) return;
        glDepthFunc(to_gl_depth_func(func));
        state_.depth_func = func;
    }

    void RenderContext::set_blend_mode(const BlendMode mode) {
        if (cache_valid_ && state_.blend_mode == mode) return;
        switch (mode) {
            case BlendMode::None:
                glDisable(GL_BLEND);
                break;
            case BlendMode::Alpha:
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                break;
            case BlendMode::PremultipliedAlpha:
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                break;
            case BlendMode::Additive:
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE);
                break;
            case BlendMode::Multiply:
                glEnable(GL_BLEND);
                glBlendFunc(GL_DST_COLOR, GL_ZERO);
                break;
        }
        state_.blend_mode = mode;
    }

    void RenderContext::set_cull_mode(const CullMode mode) {
        if (cache_valid_ && state_.cull_mode == mode) return;
        if (mode == CullMode::None) {
            glDisable(GL_CULL_FACE);
        }
        else {
            glEnable(GL_CULL_FACE);
            switch (mode) {
                case CullMode::Back: glCullFace(GL_BACK);
                    break;
                case CullMode::Front: glCullFace(GL_FRONT);
                    break;
                case CullMode::FrontAndBack: glCullFace(GL_FRONT_AND_BACK);
                    break;
                case CullMode::None: break;
            }
        }
        state_.cull_mode = mode;
    }

    void RenderContext::set_front_face(const FrontFace face) {
        if (cache_valid_ && state_.front_face == face) return;
        glFrontFace(face == FrontFace::Clockwise ? GL_CW : GL_CCW);
        state_.front_face = face;
    }

    void RenderContext::set_wireframe(const bool enabled) {
        if (cache_valid_ && state_.wireframe == enabled) return;
        glPolygonMode(GL_FRONT_AND_BACK, enabled ? GL_LINE : GL_FILL);
        state_.wireframe = enabled;
    }

    void RenderContext::set_color_write(const bool enabled) {
        if (cache_valid_ && state_.color_write == enabled) return;
        const GLboolean mask = enabled ? GL_TRUE : GL_FALSE;
        glColorMask(mask, mask, mask, mask);
        state_.color_write = enabled;
    }

    void RenderContext::set_srgb_framebuffer(const bool enabled) {
        if (cache_valid_ && state_.srgb_framebuffer == enabled) return;
        enabled ? glEnable(GL_FRAMEBUFFER_SRGB) : glDisable(GL_FRAMEBUFFER_SRGB);
        state_.srgb_framebuffer = enabled;
    }

    void RenderContext::set_polygon_offset(const bool enabled, const float factor, const float units) {
        if (cache_valid_ && state_.polygon_offset == enabled &&
            (!enabled || (state_.poly_factor == factor && state_.poly_units == units))) {
            return;
        }
        if (enabled) {
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(factor, units);
        }
        else {
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        state_.polygon_offset = enabled;
        state_.poly_factor    = factor;
        state_.poly_units     = units;
    }

    void RenderContext::draw_indexed(const uint32_t index_count, const uint32_t first_index,
                                     const int32_t vertex_offset, const PrimitiveTopology topology,
                                     const IndexType index_type) const {
        const auto* offset = reinterpret_cast<const void*>(static_cast<uintptr_t>(first_index) * index_type_size(index_type));
        glDrawElementsBaseVertex(to_gl_topology(topology), static_cast<GLsizei>(index_count),
                                 to_gl_index_type(index_type), offset, vertex_offset);
    }

    void RenderContext::draw_indexed_instanced(const uint32_t index_count, const uint32_t instance_count,
                                               const uint32_t first_index, const int32_t vertex_offset,
                                               const uint32_t base_instance, const PrimitiveTopology topology,
                                               const IndexType index_type) const {
        const auto* offset = reinterpret_cast<const void*>(static_cast<uintptr_t>(first_index) * index_type_size(index_type));
        glDrawElementsInstancedBaseVertexBaseInstance(
            to_gl_topology(topology), static_cast<GLsizei>(index_count),
            to_gl_index_type(index_type), offset,
            static_cast<GLsizei>(instance_count), vertex_offset, base_instance
        );
    }

    void RenderContext::draw_arrays(const uint32_t vertex_count, const uint32_t first,
                                    const PrimitiveTopology topology) const {
        glDrawArrays(to_gl_topology(topology), static_cast<GLint>(first), static_cast<GLsizei>(vertex_count));
    }

    void RenderContext::draw_arrays_instanced(const uint32_t vertex_count, const uint32_t instance_count,
                                              const uint32_t first, const uint32_t base_instance,
                                              const PrimitiveTopology topology) const {
        glDrawArraysInstancedBaseInstance(
            to_gl_topology(topology), static_cast<GLint>(first), static_cast<GLsizei>(vertex_count),
            static_cast<GLsizei>(instance_count), base_instance
        );
    }

    void RenderContext::dispatch_compute(const uint32_t groups_x, const uint32_t groups_y, const uint32_t groups_z) const {
        CORE_ASSERT(groups_x > 0 && groups_y > 0 && groups_z > 0, "Compute dispatch dimensions must be > 0");
        glDispatchCompute(groups_x, groups_y, groups_z);
    }

    void RenderContext::memory_barrier(const MemoryBarrier barriers) const {
        if (barriers == MemoryBarrier::None) return;
        glMemoryBarrier(to_gl_barrier_bits(barriers));
    }

    void RenderContext::push_debug_group(const std::string_view label) const {
        #if defined(DEBUG) || defined(_DEBUG)
        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, static_cast<GLsizei>(label.size()), label.data());
        #else
        (void) label;
        #endif
    }

    void RenderContext::pop_debug_group() const {
        #if defined(DEBUG) || defined(_DEBUG)
        glPopDebugGroup();
        #endif
    }
}
