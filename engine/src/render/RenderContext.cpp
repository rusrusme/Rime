//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/RenderContext.hpp"

#include <glad/glad.h>

#include "core/Log.hpp"

namespace engine {
    namespace {
        void APIENTRY gl_debug_callback(
            GLenum /*source*/, GLenum type, GLuint id, GLenum severity,
            GLsizei /*length*/, const GLchar* message, const void* /*user_param*/) {
            if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;

            switch (severity) {
                case GL_DEBUG_SEVERITY_HIGH:
                    CORE_ERROR("[OpenGL] ({}) {}", id, message);
                    break;
                case GL_DEBUG_SEVERITY_MEDIUM:
                    CORE_WARN("[OpenGL] ({}) {}", id, message);
                    break;
                default:
                    CORE_TRACE("[OpenGL] ({}) {}", id, message);
                    break;
            }
            (void) type;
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

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
        glEnable(GL_MULTISAMPLE);
        return true;
    }

    void RenderContext::shutdown() {
        // Nothing to free for GLAD; kept for symmetry with other subsystems
    }

    void RenderContext::bind_default_framebuffer() const {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void RenderContext::set_viewport(const uint32_t width, const uint32_t height) const {
        set_viewport(0, 0, width, height);
    }

    void RenderContext::set_viewport(const uint32_t x, const uint32_t y,
                                     const uint32_t width, const uint32_t height) const {
        if (width == 0 || height == 0) return;
        glViewport(static_cast<GLint>(x), static_cast<GLint>(y),
                   static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void RenderContext::clear(const float r, const float g, const float b, const float a, const bool clear_depth) const {
        glClearColor(r, g, b, a);
        GLbitfield mask = GL_COLOR_BUFFER_BIT;
        if (clear_depth) {
            mask |= GL_DEPTH_BUFFER_BIT;
        }
        glClear(mask);
    }

    void RenderContext::set_depth_test(const bool enabled) const {
        enabled ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
    }

    void RenderContext::set_blending(const bool enabled) const {
        if (enabled) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        else {
            glDisable(GL_BLEND);
        }
    }

    void RenderContext::set_cull_face(const bool enabled) const {
        enabled ? glEnable(GL_CULL_FACE) : glDisable(GL_CULL_FACE);
    }

    void RenderContext::set_wireframe(const bool enabled) const {
        glPolygonMode(GL_FRONT_AND_BACK, enabled ? GL_LINE : GL_FILL);
    }

    void RenderContext::set_depth_write(bool enabled) const {
        glDepthMask(enabled ? GL_TRUE : GL_FALSE);
    }

    void RenderContext::draw_indexed(const uint32_t index_count, const uint32_t first_index, const int32_t vertex_offset) const {
        const auto* index_offset = reinterpret_cast<const void*>(static_cast<uintptr_t>(first_index) * sizeof(uint32_t));
        glDrawElementsBaseVertex(GL_TRIANGLES, static_cast<GLsizei>(index_count), GL_UNSIGNED_INT, index_offset, vertex_offset);
    }

    void RenderContext::draw_arrays(uint32_t vertex_count, uint32_t first) const {
        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first), static_cast<GLsizei>(vertex_count));
    }
}
