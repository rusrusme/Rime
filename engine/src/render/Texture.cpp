//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/Texture.hpp"

#include <algorithm>
#include <bit>
#include <utility>
#include <glad/glad.h>
#include <stb_image.h>

#include "core/Assertions.hpp"
#include "core/Log.hpp"

namespace engine {
    namespace {
        struct GLFormatInfo {
            GLenum internal_format   = 0;
            GLenum data_format       = 0;
            GLenum data_type         = 0;
            uint32_t bytes_per_pixel = 0;
        };

        GLFormatInfo to_gl_format(const TextureFormat format) {
            switch (format) {
                case TextureFormat::R8: return {
                        .internal_format = GL_R8,
                        .data_format     = GL_RED,
                        .data_type       = GL_UNSIGNED_BYTE,
                        .bytes_per_pixel = 1
                    };
                case TextureFormat::RGB8: return {
                        .internal_format = GL_RGB8,
                        .data_format     = GL_RGB,
                        .data_type       = GL_UNSIGNED_BYTE,
                        .bytes_per_pixel = 3
                    };
                case TextureFormat::RGBA8: return {
                        .internal_format = GL_RGBA8,
                        .data_format     = GL_RGBA,
                        .data_type       = GL_UNSIGNED_BYTE,
                        .bytes_per_pixel = 4
                    };
                case TextureFormat::SRGBA8: return {
                        .internal_format = GL_SRGB8_ALPHA8,
                        .data_format     = GL_RGBA,
                        .data_type       = GL_UNSIGNED_BYTE,
                        .bytes_per_pixel = 4
                    };
                case TextureFormat::R32F: return {
                        .internal_format = GL_R32F,
                        .data_format     = GL_RED,
                        .data_type       = GL_FLOAT,
                        .bytes_per_pixel = 4
                    };
                case TextureFormat::RGBA16F: return {
                        .internal_format = GL_RGBA16F,
                        .data_format     = GL_RGBA,
                        .data_type       = GL_FLOAT,
                        .bytes_per_pixel = 16
                    };
                case TextureFormat::RGBA32F: return {
                        .internal_format = GL_RGBA32F,
                        .data_format     = GL_RGBA,
                        .data_type       = GL_FLOAT,
                        .bytes_per_pixel = 16
                    };
                case TextureFormat::R32_UINT: return {
                        .internal_format = GL_R32UI,
                        .data_format     = GL_RED_INTEGER,
                        .data_type       = GL_UNSIGNED_INT,
                        .bytes_per_pixel = 4
                    };
                case TextureFormat::Depth24Stencil8: return {
                        .internal_format = GL_DEPTH24_STENCIL8,
                        .data_format     = GL_DEPTH_STENCIL,
                        .data_type       = GL_UNSIGNED_INT_24_8,
                        .bytes_per_pixel = 4
                    };
                case TextureFormat::Depth32F: return {
                        .internal_format = GL_DEPTH_COMPONENT32F,
                        .data_format     = GL_DEPTH_COMPONENT,
                        .data_type       = GL_FLOAT,
                        .bytes_per_pixel = 4
                    };
                case TextureFormat::None: break;
            }
            CORE_ASSERT(false, "Unsupported TextureFormat");
            return {};
        }

        GLint to_gl_wrap(const TextureWrap wrap) {
            switch (wrap) {
                case TextureWrap::Repeat: return GL_REPEAT;
                case TextureWrap::ClampToEdge: return GL_CLAMP_TO_EDGE;
                case TextureWrap::MirroredRepeat: return GL_MIRRORED_REPEAT;
                case TextureWrap::Border: return GL_CLAMP_TO_BORDER;
            }
            return GL_REPEAT;
        }
    }

    Texture2D::Texture2D(const TextureSpec& spec)
        : spec_(spec) {
        allocate();
    }

    Texture2D::Texture2D(const TextureSpec& spec, const void* data, const size_t size)
        : spec_(spec) {
        allocate();
        if (data && size > 0 && valid()) {
            set_data(data, size);
        }
    }

    Texture2D::Texture2D(const std::filesystem::path& filepath, TextureSpec spec, const bool flip_y)
        : spec_(spec) {
        if (!std::filesystem::exists(filepath)) {
            CORE_ERROR("[Texture2D] Image file not found: '{}'", filepath.string());
            return;
        }

        int width    = 0;
        int height   = 0;
        int channels = 0;

        stbi_set_flip_vertically_on_load(flip_y ? 1 : 0);
        stbi_uc* pixels = stbi_load(filepath.string().c_str(), &width, &height, &channels, 4);
        if (!pixels) {
            CORE_ERROR("[Texture2D] Failed to decode image '{}': {}", filepath.string(), stbi_failure_reason());
            return;
        }

        spec_.width  = static_cast<uint32_t>(width);
        spec_.height = static_cast<uint32_t>(height);
        if (spec_.format != TextureFormat::SRGBA8) {
            spec_.format = TextureFormat::RGBA8;
        }

        allocate();
        const size_t byte_size = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
        set_data(pixels, byte_size);

        stbi_image_free(pixels);
    }

    Texture2D::~Texture2D() {
        release();
    }

    Texture2D::Texture2D(Texture2D&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          mip_levels_(std::exchange(other.mip_levels_, 1)),
          spec_(other.spec_) {}

    Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_ = std::exchange(other.renderer_id_, 0);
            mip_levels_  = std::exchange(other.mip_levels_, 1);
            spec_        = other.spec_;
        }
        return *this;
    }

    void Texture2D::set_data(const void* data, const size_t size) {
        CORE_ASSERT(renderer_id_ != 0, "Cannot upload to an invalid texture");
        CORE_ASSERT(data != nullptr, "Texture upload data is null");

        const GLFormatInfo info    = to_gl_format(spec_.format);
        const size_t expected_size = static_cast<size_t>(spec_.width) * static_cast<size_t>(spec_.height) * info.bytes_per_pixel;
        CORE_ASSERT(size == expected_size, "Texture upload size does not match texture dimensions/format");

        const bool unaligned = (info.bytes_per_pixel % 4) != 0;
        if (unaligned) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        }

        glTextureSubImage2D(
            renderer_id_, 0, 0, 0,
            static_cast<GLsizei>(spec_.width),
            static_cast<GLsizei>(spec_.height),
            info.data_format, info.data_type, data
        );

        if (unaligned) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        }

        if (spec_.generate_mipmaps && mip_levels_ > 1) {
            glGenerateTextureMipmap(renderer_id_);
        }
    }

    void Texture2D::bind(const uint32_t slot) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid texture");
        glBindTextureUnit(slot, renderer_id_);
    }

    void Texture2D::allocate() {
        if (spec_.width == 0 || spec_.height == 0 || spec_.format == TextureFormat::None) {
            CORE_ERROR("[Texture2D] Invalid texture specification ({}x{})", spec_.width, spec_.height);
            return;
        }

        const GLFormatInfo info = to_gl_format(spec_.format);

        mip_levels_ = spec_.generate_mipmaps
                          ? std::bit_width(std::max(spec_.width, spec_.height))
                          : 1u;

        glCreateTextures(GL_TEXTURE_2D, 1, &renderer_id_);
        glTextureStorage2D(
            renderer_id_,
            static_cast<GLsizei>(mip_levels_),
            info.internal_format,
            static_cast<GLsizei>(spec_.width),
            static_cast<GLsizei>(spec_.height)
        );

        const bool is_integer = spec_.format == TextureFormat::R32_UINT;
        GLint min_filter      = GL_LINEAR;
        GLint mag_filter      = GL_LINEAR;

        if (is_integer || spec_.min_filter == TextureFilter::Nearest) {
            min_filter = (spec_.generate_mipmaps && !is_integer) ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST;
        }
        else {
            min_filter = spec_.generate_mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
        }

        mag_filter = (is_integer || spec_.mag_filter == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;

        glTextureParameteri(renderer_id_, GL_TEXTURE_MIN_FILTER, min_filter);
        glTextureParameteri(renderer_id_, GL_TEXTURE_MAG_FILTER, mag_filter);
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_S, to_gl_wrap(spec_.wrap_s));
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_T, to_gl_wrap(spec_.wrap_t));

        if (spec_.generate_mipmaps && !is_integer && spec_.min_filter == TextureFilter::Linear && spec_.max_anisotropy > 1.0f) {
            float max_supported = 1.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &max_supported);
            glTextureParameterf(renderer_id_, GL_TEXTURE_MAX_ANISOTROPY, std::min(spec_.max_anisotropy, max_supported));
        }
    }

    void Texture2D::release() {
        if (renderer_id_ != 0) {
            glDeleteTextures(1, &renderer_id_);
            renderer_id_ = 0;
        }
        mip_levels_ = 1;
    }
}