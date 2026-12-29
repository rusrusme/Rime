//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/Framebuffer.hpp"

#include <algorithm>
#include <utility>
#include <glad/glad.h>

#include "core/Assertions.hpp"
#include "core/Log.hpp"

namespace engine {
    namespace {
        bool is_depth_format(const TextureFormat format) {
            return format == TextureFormat::Depth24Stencil8 || format == TextureFormat::Depth32F;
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
          depth_attachment_(std::move(other.depth_attachment_)) {}

    Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_ = std::exchange(other.renderer_id_, 0);
            spec_ = std::move(other.spec_);
            color_attachments_ = std::move(other.color_attachments_);
            depth_attachment_ = std::move(other.depth_attachment_);
        }
        return *this;
    }

    void Framebuffer::bind() const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid framebuffer");
        glBindFramebuffer(GL_FRAMEBUFFER, renderer_id_);
        glViewport(0, 0, static_cast<GLsizei>(spec_.width), static_cast<GLsizei>(spec_.height));
    }

    void Framebuffer::bind_layer(const uint32_t layer) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid framebuffer");
        CORE_ASSERT(layer < spec_.layers, "Framebuffer layer index out of bounds");

        for (size_t i = 0; i < color_attachments_.size(); ++i) {
            glNamedFramebufferTextureLayer(
                renderer_id_,
                static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i),
                color_attachments_[i].renderer_id(),
                0,
                static_cast<GLint>(layer)
            );
        }

        if (depth_attachment_.valid()) {
            const GLenum attachment_type = (depth_attachment_.spec().format == TextureFormat::Depth24Stencil8)
                                           ? GL_DEPTH_STENCIL_ATTACHMENT
                                           : GL_DEPTH_ATTACHMENT;
            glNamedFramebufferTextureLayer(
                renderer_id_,
                attachment_type,
                depth_attachment_.renderer_id(),
                0,
                static_cast<GLint>(layer)
            );
        }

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
        spec_.width = width;
        spec_.height = height;
        invalidate();
    }

    void Framebuffer::clear_color(const uint32_t index, const float r, const float g, const float b, const float a) const {
        CORE_ASSERT(renderer_id_ != 0 && index < color_attachments_.size());
        CORE_ASSERT(color_attachments_[index].spec().format != TextureFormat::R32_UINT,
                    "Use clear_color_uint() for R32_UINT integer attachments");
        const float rgba[4] = {r, g, b, a};
        glClearNamedFramebufferfv(renderer_id_, GL_COLOR, static_cast<GLint>(index), rgba);
    }

    void Framebuffer::clear_color_uint(const uint32_t index, const uint32_t value) const {
        CORE_ASSERT(renderer_id_ != 0 && index < color_attachments_.size());
        CORE_ASSERT(color_attachments_[index].spec().format == TextureFormat::R32_UINT,
                    "clear_color_uint() requires an R32_UINT attachment");
        const GLuint v[4] = {value, 0, 0, 0};
        glClearNamedFramebufferuiv(renderer_id_, GL_COLOR, static_cast<GLint>(index), v);
    }

    void Framebuffer::clear_depth(const float depth) const {
        CORE_ASSERT(renderer_id_ != 0 && depth_attachment_.valid());
        glClearNamedFramebufferfv(renderer_id_, GL_DEPTH, 0, &depth);
    }

    void Framebuffer::clear_depth_stencil(const float depth, const int32_t stencil) const {
        CORE_ASSERT(renderer_id_ != 0 && depth_attachment_.valid());
        CORE_ASSERT(depth_attachment_.spec().format == TextureFormat::Depth24Stencil8,
                    "clear_depth_stencil() requires a Depth24Stencil8 attachment");
        glClearNamedFramebufferfi(renderer_id_, GL_DEPTH_STENCIL, 0, depth, stencil);
    }

    uint32_t Framebuffer::read_pixel_uint(const uint32_t color_index, const uint32_t x, const uint32_t y) const {
        CORE_ASSERT(renderer_id_ != 0 && color_index < color_attachments_.size());
        CORE_ASSERT(spec_.samples == 1, "Cannot read pixels directly from a multisampled framebuffer; resolve first");
        CORE_ASSERT(color_attachments_[color_index].spec().format == TextureFormat::R32_UINT,
                    "read_pixel_uint() requires an R32_UINT attachment");

        if (x >= spec_.width || y >= spec_.height) {
            return 0;
        }

        GLint prev_read_fbo = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_read_fbo);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, renderer_id_);
        glNamedFramebufferReadBuffer(renderer_id_, static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + color_index));

        uint32_t pixel = 0;
        glReadPixels(static_cast<GLint>(x), static_cast<GLint>(y), 1, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, &pixel);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prev_read_fbo));
        return pixel;
    }

    void Framebuffer::blit_to(const Framebuffer& target,
                              const ClearFlags mask,
                              const uint32_t src_color_index,
                              const uint32_t dst_color_index,
                              const TextureFilter filter) const {
        CORE_ASSERT(renderer_id_ != 0 && target.valid(), "Cannot blit invalid framebuffers");
        if (mask == ClearFlags::None) return;

        GLbitfield gl_mask = 0;
        bool force_nearest = false;

        const bool blit_color = has_flag(mask, ClearFlags::Color);
        const bool blit_depth = has_flag(mask, ClearFlags::Depth);
        const bool blit_stencil = has_flag(mask, ClearFlags::Stencil);

        if (blit_color) {
            CORE_ASSERT(src_color_index < color_attachments_.size() &&
                        dst_color_index < target.color_attachments_.size(),
                        "Color attachment index out of bounds for blit");
            gl_mask |= GL_COLOR_BUFFER_BIT;
            if (color_attachments_[src_color_index].spec().format == TextureFormat::R32_UINT) {
                force_nearest = true;
            }
        }
        if (blit_depth) {
            CORE_ASSERT(depth_attachment_.valid() && target.depth_attachment_.valid(),
                        "Depth blit requires depth attachments on both framebuffers");
            gl_mask |= GL_DEPTH_BUFFER_BIT;
            force_nearest = true;
        }
        if (blit_stencil) {
            CORE_ASSERT(depth_attachment_.valid() && target.depth_attachment_.valid(),
                        "Stencil blit requires depth-stencil attachments on both framebuffers");
            gl_mask |= GL_STENCIL_BUFFER_BIT;
            force_nearest = true;
        }

        if (spec_.samples > 1) {
            CORE_ASSERT(spec_.width == target.width() && spec_.height == target.height(),
                        "MSAA resolve requires matching source and target dimensions");
        }

        if (blit_color) {
            glNamedFramebufferReadBuffer(renderer_id_, static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + src_color_index));
            if (target.color_attachments_.size() > 1) {
                glNamedFramebufferDrawBuffer(target.renderer_id_, static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + dst_color_index));
            }
        }

        const GLenum gl_filter = (force_nearest || filter == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;

        glBlitNamedFramebuffer(
            renderer_id_, target.renderer_id_,
            0, 0, static_cast<GLint>(spec_.width), static_cast<GLint>(spec_.height),
            0, 0, static_cast<GLint>(target.width()), static_cast<GLint>(target.height()),
            gl_mask, gl_filter
        );

        if (blit_color && target.color_attachments_.size() > 1) {
            target.apply_draw_buffers();
        }
    }

    void Framebuffer::blit_to_screen(const uint32_t target_width,
                                     const uint32_t target_height,
                                     const uint32_t color_index,
                                     const TextureFilter filter) const {
        CORE_ASSERT(renderer_id_ != 0 && color_index < color_attachments_.size());
        if (target_width == 0 || target_height == 0) return;

        if (spec_.samples > 1) {
            CORE_ASSERT(spec_.width == target_width && spec_.height == target_height,
                        "MSAA blit to screen requires matching dimensions");
        }

        const bool is_integer = color_attachments_[color_index].spec().format == TextureFormat::R32_UINT;
        const GLenum gl_filter = (is_integer || filter == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;

        glNamedFramebufferReadBuffer(renderer_id_, static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + color_index));
        glBlitNamedFramebuffer(
            renderer_id_, 0,
            0, 0, static_cast<GLint>(spec_.width), static_cast<GLint>(spec_.height),
            0, 0, static_cast<GLint>(target_width), static_cast<GLint>(target_height),
            GL_COLOR_BUFFER_BIT, gl_filter
        );
    }

    const Texture2D& Framebuffer::color_attachment(const uint32_t index) const {
        CORE_ASSERT(index < color_attachments_.size(), "Color attachment index out of bounds");
        return color_attachments_[index];
    }

    uint32_t Framebuffer::color_attachment_id(const uint32_t index) const {
        return color_attachment(index).renderer_id();
    }

    void Framebuffer::invalidate() {
        if (spec_.width == 0 || spec_.height == 0) {
            CORE_WARN("[Framebuffer] Attempted to invalidate with zero dimensions");
            return;
        }

        release();
        spec_.layers = std::max(spec_.layers, 1u);

        std::vector<TextureFormat> color_formats;
        TextureFormat depth_format = TextureFormat::None;

        for (const TextureFormat format : spec_.attachments) {
            if (is_depth_format(format)) {
                CORE_ASSERT(depth_format == TextureFormat::None, "Framebuffer supports only one depth attachment");
                depth_format = format;
            }
            else if (format != TextureFormat::None) {
                color_formats.push_back(format);
            }
        }

        glCreateFramebuffers(1, &renderer_id_);

        color_attachments_.reserve(color_formats.size());
        for (size_t i = 0; i < color_formats.size(); ++i) {
            const bool is_integer = color_formats[i] == TextureFormat::R32_UINT;
            const TextureFilter filter = is_integer ? TextureFilter::Nearest : TextureFilter::Linear;

            TextureSpec tex_spec{};
            tex_spec.width = spec_.width;
            tex_spec.height = spec_.height;
            tex_spec.layers = spec_.layers;
            tex_spec.samples = spec_.samples;
            tex_spec.format = color_formats[i];
            tex_spec.min_filter = filter;
            tex_spec.mag_filter = filter;
            tex_spec.wrap_s = TextureWrap::ClampToEdge;
            tex_spec.wrap_t = TextureWrap::ClampToEdge;
            tex_spec.generate_mipmaps = false;
            tex_spec.max_anisotropy = 1.0f;

            color_attachments_.emplace_back(tex_spec);
            spec_.samples = color_attachments_.back().samples();

            const auto attachment = static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i);
            if (spec_.layers > 1) {
                glNamedFramebufferTextureLayer(renderer_id_, attachment, color_attachments_.back().renderer_id(), 0, 0);
            }
            else {
                glNamedFramebufferTexture(renderer_id_, attachment, color_attachments_.back().renderer_id(), 0);
            }
        }

        if (depth_format != TextureFormat::None) {
            TextureSpec depth_spec{};
            depth_spec.width = spec_.width;
            depth_spec.height = spec_.height;
            depth_spec.layers = spec_.layers;
            depth_spec.samples = spec_.samples;
            depth_spec.format = depth_format;
            depth_spec.min_filter = spec_.depth_compare ? TextureFilter::Linear : TextureFilter::Nearest;
            depth_spec.mag_filter = spec_.depth_compare ? TextureFilter::Linear : TextureFilter::Nearest;
            depth_spec.wrap_s = TextureWrap::Border;
            depth_spec.wrap_t = TextureWrap::Border;
            depth_spec.border_color = {1.0f, 1.0f, 1.0f, 1.0f};
            depth_spec.generate_mipmaps = false;
            depth_spec.depth_compare = spec_.depth_compare;
            depth_spec.max_anisotropy = 1.0f;

            depth_attachment_ = Texture2D(depth_spec);
            spec_.samples = depth_attachment_.samples();

            const GLenum attachment_type = (depth_format == TextureFormat::Depth24Stencil8)
                                           ? GL_DEPTH_STENCIL_ATTACHMENT
                                           : GL_DEPTH_ATTACHMENT;
            if (spec_.layers > 1) {
                glNamedFramebufferTextureLayer(renderer_id_, attachment_type, depth_attachment_.renderer_id(), 0, 0);
            }
            else {
                glNamedFramebufferTexture(renderer_id_, attachment_type, depth_attachment_.renderer_id(), 0);
            }
        }

        apply_draw_buffers();

        const GLenum status = glCheckNamedFramebufferStatus(renderer_id_, GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            CORE_ERROR("[Framebuffer] Incomplete framebuffer (status: 0x{:X})", status);
            release();
        }
    }

    void Framebuffer::apply_draw_buffers() const {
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
    }

    void Framebuffer::release() {
        if (renderer_id_ != 0) {
            glDeleteFramebuffers(1, &renderer_id_);
            renderer_id_ = 0;
        }
        color_attachments_.clear();
        depth_attachment_ = Texture2D{};
    }
}
