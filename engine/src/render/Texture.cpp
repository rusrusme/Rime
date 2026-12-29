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
            GLenum internal_format = 0;
            GLenum data_format = 0;
            GLenum data_type = 0;
            uint32_t bytes_per_pixel = 0; // CPU upload pixel stride for data_format + data_type
        };

        bool is_depth_format(const TextureFormat format) {
            return format == TextureFormat::Depth24Stencil8 || format == TextureFormat::Depth32F;
        }

        bool is_integer_format(const TextureFormat format) {
            return format == TextureFormat::R32_UINT;
        }

        GLFormatInfo to_gl_format(const TextureFormat format) {
            switch (format) {
                case TextureFormat::R8:
                    return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1};
                case TextureFormat::RGB8:
                    return {GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, 3};
                case TextureFormat::RGBA8:
                    return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4};
                case TextureFormat::SRGBA8:
                    return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, 4};
                case TextureFormat::R32F:
                    return {GL_R32F, GL_RED, GL_FLOAT, 4};
                case TextureFormat::RGBA16F:
                    return {GL_RGBA16F, GL_RGBA, GL_FLOAT, 16}; // Uploaded as float[4]
                case TextureFormat::RGBA32F:
                    return {GL_RGBA32F, GL_RGBA, GL_FLOAT, 16};
                case TextureFormat::R32_UINT:
                    return {GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, 4};
                case TextureFormat::Depth24Stencil8:
                    return {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, 4};
                case TextureFormat::Depth32F:
                    return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, 4};
                case TextureFormat::None:
                    break;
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

        GLenum to_gl_access(const ImageAccess access) {
            switch (access) {
                case ImageAccess::ReadOnly: return GL_READ_ONLY;
                case ImageAccess::WriteOnly: return GL_WRITE_ONLY;
                case ImageAccess::ReadWrite: return GL_READ_WRITE;
            }
            return GL_READ_WRITE;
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

        spec_.layers = 1;
        spec_.samples = 1;
        const std::string path_str = filepath.string();

        int width = 0;
        int height = 0;
        int channels = 0;

        stbi_set_flip_vertically_on_load(flip_y ? 1 : 0);

        if (stbi_is_hdr(path_str.c_str())) {
            float* pixels = stbi_loadf(path_str.c_str(), &width, &height, &channels, 4);
            if (!pixels) {
                CORE_ERROR("[Texture2D] Failed to decode HDR image '{}': {}", path_str, stbi_failure_reason());
                return;
            }

            spec_.width = static_cast<uint32_t>(width);
            spec_.height = static_cast<uint32_t>(height);
            if (spec_.format != TextureFormat::RGBA32F) {
                spec_.format = TextureFormat::RGBA16F;
            }

            allocate();
            const size_t byte_size = static_cast<size_t>(width) * static_cast<size_t>(height) * 4 * sizeof(float);
            set_data(pixels, byte_size);
            stbi_image_free(pixels);
            return;
        }

        const int desired_channels = (spec_.format == TextureFormat::R8) ? 1 : 4;
        stbi_uc* pixels = stbi_load(path_str.c_str(), &width, &height, &channels, desired_channels);
        if (!pixels) {
            CORE_ERROR("[Texture2D] Failed to decode image '{}': {}", path_str, stbi_failure_reason());
            return;
        }

        spec_.width = static_cast<uint32_t>(width);
        spec_.height = static_cast<uint32_t>(height);
        if (desired_channels == 1) {
            spec_.format = TextureFormat::R8;
        }
        else if (spec_.format != TextureFormat::SRGBA8) {
            spec_.format = TextureFormat::RGBA8;
        }

        allocate();
        const size_t byte_size = static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(desired_channels);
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
            mip_levels_ = std::exchange(other.mip_levels_, 1);
            spec_ = other.spec_;
        }
        return *this;
    }

    void Texture2D::set_data(const void* data, const size_t size) {
        set_sub_data(0, 0, spec_.width, spec_.height, data, size);
    }

    void Texture2D::set_sub_data(const uint32_t x, const uint32_t y,
                                 const uint32_t width, const uint32_t height,
                                 const void* data, const size_t size) {
        CORE_ASSERT(renderer_id_ != 0, "Cannot upload to an invalid texture");
        CORE_ASSERT(!is_multisampled(), "Cannot upload CPU data to a multisampled texture");
        CORE_ASSERT(!is_array(), "Cannot upload 2D CPU data to a texture array via set_sub_data()");
        CORE_ASSERT(data != nullptr, "Texture upload data is null");
        CORE_ASSERT(x + width <= spec_.width && y + height <= spec_.height, "Texture sub-upload out of bounds");

        const GLFormatInfo info = to_gl_format(spec_.format);
        const size_t expected_size = static_cast<size_t>(width) * static_cast<size_t>(height) * info.bytes_per_pixel;
        CORE_ASSERT(size == expected_size, "Texture upload size does not match region dimensions/format");

        const bool unaligned = (info.bytes_per_pixel % 4) != 0;
        if (unaligned) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        }

        glTextureSubImage2D(
            renderer_id_, 0,
            static_cast<GLint>(x), static_cast<GLint>(y),
            static_cast<GLsizei>(width), static_cast<GLsizei>(height),
            info.data_format, info.data_type, data
        );

        if (unaligned) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        }

        if (spec_.generate_mipmaps && mip_levels_ > 1) {
            glGenerateTextureMipmap(renderer_id_);
        }
    }

    void Texture2D::generate_mipmaps() const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot generate mipmaps for an invalid texture");
        CORE_ASSERT(!is_multisampled(), "Multisampled textures do not support mipmaps");
        if (mip_levels_ > 1) {
            glGenerateTextureMipmap(renderer_id_);
        }
    }

    void Texture2D::bind(const uint32_t slot) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid texture");
        glBindTextureUnit(slot, renderer_id_);
    }

    void Texture2D::bind_image(const uint32_t unit, const ImageAccess access, const uint32_t mip_level) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid texture as an image");
        CORE_ASSERT(!is_multisampled(), "Multisampled textures cannot be bound as shader images");
        CORE_ASSERT(!is_array(), "Array textures cannot be bound as single-layer images via bind_image()");
        CORE_ASSERT(mip_level < mip_levels_, "Image mip level out of range");
        CORE_ASSERT(!is_depth_format(spec_.format) && spec_.format != TextureFormat::RGB8 &&
                    spec_.format != TextureFormat::SRGBA8,
                    "TextureFormat is not supported for shader image load/store");

        const GLFormatInfo info = to_gl_format(spec_.format);
        glBindImageTexture(
            unit,
            renderer_id_,
            static_cast<GLint>(mip_level),
            GL_FALSE,
            0,
            to_gl_access(access),
            info.internal_format
        );
    }

    void Texture2D::allocate() {
        if (spec_.width == 0 || spec_.height == 0 || spec_.format == TextureFormat::None) {
            CORE_ERROR("[Texture2D] Invalid texture specification ({}x{})", spec_.width, spec_.height);
            return;
        }

        static const GLint max_samples = [] {
            GLint v = 1;
            glGetIntegerv(GL_MAX_SAMPLES, &v);
            return std::max(v, 1);
        }();

        static const float max_aniso = [] {
            float v = 1.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &v);
            return std::max(v, 1.0f);
        }();

        spec_.layers = std::max(spec_.layers, 1u);
        spec_.samples = std::clamp(spec_.samples, 1u, static_cast<uint32_t>(max_samples));

        const GLFormatInfo info = to_gl_format(spec_.format);
        const bool multisampled = spec_.samples > 1;
        const bool is_integer = is_integer_format(spec_.format);
        const bool is_depth = is_depth_format(spec_.format);

        if (multisampled) {
            CORE_ASSERT(spec_.layers == 1, "Multisampled array textures are not supported");
            mip_levels_ = 1;
            glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &renderer_id_);
            glTextureStorage2DMultisample(
                renderer_id_,
                static_cast<GLsizei>(spec_.samples),
                info.internal_format,
                static_cast<GLsizei>(spec_.width),
                static_cast<GLsizei>(spec_.height),
                GL_TRUE
            );
            // Sampler parameters are invalid on GL_TEXTURE_2D_MULTISAMPLE
            return;
        }

        const bool use_mips = spec_.generate_mipmaps && !is_integer && !is_depth;
        mip_levels_ = use_mips ? std::bit_width(std::max(spec_.width, spec_.height)) : 1u;

        if (spec_.layers > 1) {
            glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &renderer_id_);
            glTextureStorage3D(
                renderer_id_,
                static_cast<GLsizei>(mip_levels_),
                info.internal_format,
                static_cast<GLsizei>(spec_.width),
                static_cast<GLsizei>(spec_.height),
                static_cast<GLsizei>(spec_.layers)
            );
        }
        else {
            glCreateTextures(GL_TEXTURE_2D, 1, &renderer_id_);
            glTextureStorage2D(
                renderer_id_,
                static_cast<GLsizei>(mip_levels_),
                info.internal_format,
                static_cast<GLsizei>(spec_.width),
                static_cast<GLsizei>(spec_.height)
            );
        }

        GLint min_filter = GL_LINEAR;
        GLint mag_filter = GL_LINEAR;

        if (is_integer || spec_.min_filter == TextureFilter::Nearest) {
            min_filter = use_mips ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST;
        }
        else {
            min_filter = use_mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
        }

        mag_filter = (is_integer || spec_.mag_filter == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;

        glTextureParameteri(renderer_id_, GL_TEXTURE_MIN_FILTER, min_filter);
        glTextureParameteri(renderer_id_, GL_TEXTURE_MAG_FILTER, mag_filter);
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_S, to_gl_wrap(spec_.wrap_s));
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_T, to_gl_wrap(spec_.wrap_t));

        if (spec_.wrap_s == TextureWrap::Border || spec_.wrap_t == TextureWrap::Border) {
            glTextureParameterfv(renderer_id_, GL_TEXTURE_BORDER_COLOR, spec_.border_color.data());
        }

        if (is_depth && spec_.depth_compare) {
            glTextureParameteri(renderer_id_, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTextureParameteri(renderer_id_, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        }

        if (use_mips && spec_.min_filter == TextureFilter::Linear && spec_.max_anisotropy > 1.0f) {
            glTextureParameterf(renderer_id_, GL_TEXTURE_MAX_ANISOTROPY, std::min(spec_.max_anisotropy, max_aniso));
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
