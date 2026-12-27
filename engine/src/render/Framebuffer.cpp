//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/Framebuffer.hpp"

#include <utility>
#include <glad/glad.h>

#include "core/Assertions.hpp"
#include "core/Log.hpp"

namespace engine {
    namespace {
        bool is_depth_format(const TextureFormat format) {
            return format == TextureFormat::Depth24Stencil8 || format == TextureFormat::Depth32F;
        }

        GLenum to_gl_internal_format(const TextureFormat format) {
            switch (format) {
                case TextureFormat::RGBA8: return GL_RGBA8;
                case TextureFormat::RGB8: return GL_RGB8;
                case TextureFormat::RGBA16F: return GL_RGBA16F;
                case TextureFormat::RGBA32F: return GL_RGBA32F;
                case TextureFormat::R32_UINT: return GL_R32UI;
                case TextureFormat::Depth24Stencil8: return GL_DEPTH24_STENCIL8;
                case TextureFormat::Depth32F: return GL_DEPTH_COMPONENT32F;
                case TextureFormat::R8: return GL_R8;
                case TextureFormat::SRGBA8: return GL_SRGB8_ALPHA8;
                case TextureFormat::R32F: return GL_R32F;
                case TextureFormat::None: break;
            }
            CORE_ASSERT(false, "Unsupported TextureFormat for Framebuffer");
            return 0;
        }
    }

    Framebuffer::Framebuffer(FramebufferSpec spec)
        : spec_(std::move(spec)) {
        invalidate();
    }

    Framebuffer::~Framebuffer() {
        release();
    }

    Framebuffer::Framebuffer(Framebuffer&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          spec_(std::move(other.spec_)),
          color_attachments_(std::move(other.color_attachments_)),
          depth_attachment_(std::exchange(other.depth_attachment_, 0)) {}

    Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_       = std::exchange(other.renderer_id_, 0);
            spec_              = std::move(other.spec_);
            color_attachments_ = std::move(other.color_attachments_);
            depth_attachment_  = std::exchange(other.depth_attachment_, 0);
        }
        return *this;
    }

    void Framebuffer::bind() const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid framebuffer");
        glBindFramebuffer(GL_FRAMEBUFFER, renderer_id_);
        glViewport(0, 0, static_cast<GLsizei>(spec_.width), static_cast<GLsizei>(spec_.height));
    }

    void Framebuffer::unbind() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void Framebuffer::resize(const uint32_t width, const uint32_t height) {
        if (width == 0 || height == 0 || (spec_.width == width && spec_.height == height)) {
            return;
        }
        spec_.width  = width;
        spec_.height = height;
        invalidate();
    }

    void Framebuffer::clear_color(const uint32_t index, const float r, const float g, const float b, const float a) const {
        CORE_ASSERT(renderer_id_ != 0 && index < color_attachments_.size());
        const float rgba[4] = {r, g, b, a};
        glClearNamedFramebufferfv(renderer_id_, GL_COLOR, static_cast<GLint>(index), rgba);
    }

    void Framebuffer::clear_depth(const float depth) const {
        CORE_ASSERT(renderer_id_ != 0 && depth_attachment_ != 0);
        glClearNamedFramebufferfv(renderer_id_, GL_DEPTH, 0, &depth);
    }

    void Framebuffer::blit_to_screen(const uint32_t target_width, const uint32_t target_height, const uint32_t color_index) const {
        CORE_ASSERT(renderer_id_ != 0 && color_index < color_attachments_.size());
        if (target_width == 0 || target_height == 0) return;

        glNamedFramebufferReadBuffer(renderer_id_, static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + color_index));
        glBlitNamedFramebuffer(
            renderer_id_, 0,
            0, 0, static_cast<GLint>(spec_.width), static_cast<GLint>(spec_.height),
            0, 0, static_cast<GLint>(target_width), static_cast<GLint>(target_height),
            GL_COLOR_BUFFER_BIT, GL_NEAREST
        );
    }

    uint32_t Framebuffer::color_attachment_id(const uint32_t index) const {
        CORE_ASSERT(index < color_attachments_.size(), "Color attachment index out of bounds");
        return color_attachments_[index];
    }

    void Framebuffer::invalidate() {
        if (spec_.width == 0 || spec_.height == 0) {
            CORE_WARN("[Framebuffer] Attempted to invalidate with zero dimensions");
            return;
        }

        release();

        std::vector<TextureFormat> color_formats;
        TextureFormat depth_format = TextureFormat::None;

        for (const TextureFormat format : spec_.attachments) {
            if (is_depth_format(format)) {
                depth_format = format;
            }
            else if (format != TextureFormat::None) {
                color_formats.push_back(format);
            }
        }

        glCreateFramebuffers(1, &renderer_id_);

        const bool multisampled = spec_.samples > 1;
        const GLenum target     = multisampled ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;

        if (!color_formats.empty()) {
            color_attachments_.resize(color_formats.size());
            glCreateTextures(target, static_cast<GLsizei>(color_attachments_.size()), color_attachments_.data());

            for (size_t i = 0; i < color_attachments_.size(); ++i) {
                const GLenum internal_format = to_gl_internal_format(color_formats[i]);

                if (multisampled) {
                    glTextureStorage2DMultisample(
                        color_attachments_[i],
                        static_cast<GLsizei>(spec_.samples),
                        internal_format,
                        static_cast<GLsizei>(spec_.width),
                        static_cast<GLsizei>(spec_.height),
                        GL_TRUE
                    );
                }
                else {
                    glTextureStorage2D(
                        color_attachments_[i], 1, internal_format,
                        static_cast<GLsizei>(spec_.width),
                        static_cast<GLsizei>(spec_.height)
                    );

                    const GLint filter = (color_formats[i] == TextureFormat::R32_UINT) ? GL_NEAREST : GL_LINEAR;
                    glTextureParameteri(color_attachments_[i], GL_TEXTURE_MIN_FILTER, filter);
                    glTextureParameteri(color_attachments_[i], GL_TEXTURE_MAG_FILTER, filter);
                    glTextureParameteri(color_attachments_[i], GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTextureParameteri(color_attachments_[i], GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                }

                glNamedFramebufferTexture(
                    renderer_id_,
                    static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i),
                    color_attachments_[i],
                    0
                );
            }
        }

        if (depth_format != TextureFormat::None) {
            glCreateTextures(target, 1, &depth_attachment_);
            const GLenum internal_format = to_gl_internal_format(depth_format);

            if (multisampled) {
                glTextureStorage2DMultisample(
                    depth_attachment_,
                    static_cast<GLsizei>(spec_.samples),
                    internal_format,
                    static_cast<GLsizei>(spec_.width),
                    static_cast<GLsizei>(spec_.height),
                    GL_TRUE
                );
            }
            else {
                glTextureStorage2D(
                    depth_attachment_, 1, internal_format,
                    static_cast<GLsizei>(spec_.width),
                    static_cast<GLsizei>(spec_.height)
                );

                glTextureParameteri(depth_attachment_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTextureParameteri(depth_attachment_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTextureParameteri(depth_attachment_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
                glTextureParameteri(depth_attachment_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

                constexpr float border_color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                glTextureParameterfv(depth_attachment_, GL_TEXTURE_BORDER_COLOR, border_color);
            }

            const GLenum attachment_type = (depth_format == TextureFormat::Depth24Stencil8)
                                               ? GL_DEPTH_STENCIL_ATTACHMENT
                                               : GL_DEPTH_ATTACHMENT;
            glNamedFramebufferTexture(renderer_id_, attachment_type, depth_attachment_, 0);
        }

        if (!color_attachments_.empty()) {
            std::vector<GLenum> draw_buffers(color_attachments_.size());
            for (size_t i = 0; i < draw_buffers.size(); ++i) {
                draw_buffers[i] = static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i);
            }
            glNamedFramebufferDrawBuffers(renderer_id_, static_cast<GLsizei>(draw_buffers.size()), draw_buffers.data());
        }
        else {
            glNamedFramebufferDrawBuffer(renderer_id_, GL_NONE);
            glNamedFramebufferReadBuffer(renderer_id_, GL_NONE);
        }

        const GLenum status = glCheckNamedFramebufferStatus(renderer_id_, GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            CORE_ERROR("[Framebuffer] Incomplete framebuffer (status: 0x{:X})", status);
            release();
        }
    }

    void Framebuffer::release() {
        if (renderer_id_ != 0) {
            glDeleteFramebuffers(1, &renderer_id_);
            renderer_id_ = 0;
        }
        if (!color_attachments_.empty()) {
            glDeleteTextures(static_cast<GLsizei>(color_attachments_.size()), color_attachments_.data());
            color_attachments_.clear();
        }
        if (depth_attachment_ != 0) {
            glDeleteTextures(1, &depth_attachment_);
            depth_attachment_ = 0;
        }
    }
}