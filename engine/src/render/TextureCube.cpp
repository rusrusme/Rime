//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/TextureCube.hpp"

#include <bit>
#include <string>
#include <utility>
#include <glad/glad.h>
#include <stb_image.h>

#include "core/Assertions.hpp"
#include "core/Log.hpp"

namespace engine {
    namespace {
        struct CubeGLFormatInfo {
            GLenum internal_format = 0;
            GLenum data_format = 0;
            GLenum data_type = 0;
            uint32_t bytes_per_pixel = 0;
        };

        CubeGLFormatInfo to_gl_format(const TextureFormat format) {
            switch (format) {
                case TextureFormat::R8: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1};
                case TextureFormat::RGB8: return {GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, 3};
                case TextureFormat::RGBA8: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4};
                case TextureFormat::SRGBA8: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, 4};
                case TextureFormat::R32F: return {GL_R32F, GL_RED, GL_FLOAT, 4};
                case TextureFormat::RGBA16F: return {GL_RGBA16F, GL_RGBA, GL_FLOAT, 16};
                case TextureFormat::RGBA32F: return {GL_RGBA32F, GL_RGBA, GL_FLOAT, 16};
                default: break;
            }
            CORE_ASSERT(false, "Unsupported TextureFormat for TextureCube");
            return {};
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

    TextureCube::TextureCube(const TextureCubeSpec& spec)
        : spec_(spec) {
        allocate();
    }

    TextureCube::TextureCube(const std::array<std::filesystem::path, 6>& face_paths, TextureCubeSpec spec)
        : spec_(spec) {
        stbi_set_flip_vertically_on_load(0);

        for (uint32_t face = 0; face < 6; ++face) {
            const auto& path = face_paths[face];
            if (!std::filesystem::exists(path)) {
                CORE_ERROR("[TextureCube] Face {} file not found: '{}'", face, path.string());
                release();
                return;
            }

            const std::string path_str = path.string();
            int w = 0, h = 0, ch = 0;

            if (stbi_is_hdr(path_str.c_str())) {
                float* pixels = stbi_loadf(path_str.c_str(), &w, &h, &ch, 4);
                if (!pixels || w != h) {
                    CORE_ERROR("[TextureCube] Failed to load square HDR face {}: '{}'", face, path_str);
                    if (pixels) stbi_image_free(pixels);
                    release();
                    return;
                }

                if (face == 0) {
                    spec_.size = static_cast<uint32_t>(w);
                    if (spec_.format != TextureFormat::RGBA32F) {
                        spec_.format = TextureFormat::RGBA16F;
                    }
                    allocate();
                }
                else if (static_cast<uint32_t>(w) != spec_.size) {
                    CORE_ERROR("[TextureCube] Face {} dimensions ({}x{}) do not match face 0 ({}x{})", face, w, h, spec_.size, spec_.size);
                    stbi_image_free(pixels);
                    release();
                    return;
                }

                const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4 * sizeof(float);
                set_face_data(face, pixels, bytes);
                stbi_image_free(pixels);
            }
            else {
                stbi_uc* pixels = stbi_load(path_str.c_str(), &w, &h, &ch, 4);
                if (!pixels || w != h) {
                    CORE_ERROR("[TextureCube] Failed to load square face {}: '{}'", face, path_str);
                    if (pixels) stbi_image_free(pixels);
                    release();
                    return;
                }

                if (face == 0) {
                    spec_.size = static_cast<uint32_t>(w);
                    if (spec_.format != TextureFormat::SRGBA8) {
                        spec_.format = TextureFormat::RGBA8;
                    }
                    allocate();
                }
                else if (static_cast<uint32_t>(w) != spec_.size) {
                    CORE_ERROR("[TextureCube] Face {} dimensions ({}x{}) do not match face 0 ({}x{})", face, w, h, spec_.size, spec_.size);
                    stbi_image_free(pixels);
                    release();
                    return;
                }

                const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
                set_face_data(face, pixels, bytes);
                stbi_image_free(pixels);
            }
        }

        if (valid() && spec_.generate_mipmaps && mip_levels_ > 1) {
            generate_mipmaps();
        }
    }

    TextureCube::~TextureCube() {
        release();
    }

    TextureCube::TextureCube(TextureCube&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          mip_levels_(std::exchange(other.mip_levels_, 1)),
          spec_(other.spec_) {}

    TextureCube& TextureCube::operator=(TextureCube&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_ = std::exchange(other.renderer_id_, 0);
            mip_levels_ = std::exchange(other.mip_levels_, 1);
            spec_ = other.spec_;
        }
        return *this;
    }

    void TextureCube::set_face_data(const uint32_t face_index, const void* data, const size_t size) {
        CORE_ASSERT(renderer_id_ != 0, "Cannot upload to an invalid TextureCube");
        CORE_ASSERT(face_index < 6, "TextureCube face index must be in [0, 5]");
        CORE_ASSERT(data != nullptr, "TextureCube face upload data is null");

        const CubeGLFormatInfo info = to_gl_format(spec_.format);
        const size_t expected = static_cast<size_t>(spec_.size) * static_cast<size_t>(spec_.size) * info.bytes_per_pixel;
        CORE_ASSERT(size == expected, "TextureCube face upload size mismatch");

        const bool unaligned = (info.bytes_per_pixel % 4) != 0;
        if (unaligned) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        }

        glTextureSubImage3D(
            renderer_id_,
            0,
            0, 0, static_cast<GLint>(face_index),
            static_cast<GLsizei>(spec_.size),
            static_cast<GLsizei>(spec_.size),
            1,
            info.data_format,
            info.data_type,
            data
        );

        if (unaligned) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        }
    }

    void TextureCube::generate_mipmaps() const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot generate mipmaps for an invalid TextureCube");
        if (mip_levels_ > 1) {
            glGenerateTextureMipmap(renderer_id_);
        }
    }

    void TextureCube::bind(const uint32_t slot) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid TextureCube");
        glBindTextureUnit(slot, renderer_id_);
    }

    void TextureCube::bind_image(const uint32_t unit, const ImageAccess access, const uint32_t mip_level) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid TextureCube as an image");
        CORE_ASSERT(mip_level < mip_levels_, "TextureCube image mip level out of range");
        CORE_ASSERT(spec_.format != TextureFormat::RGB8 && spec_.format != TextureFormat::SRGBA8,
                    "TextureFormat is not supported for shader image load/store");

        const CubeGLFormatInfo info = to_gl_format(spec_.format);
        glBindImageTexture(
            unit,
            renderer_id_,
            static_cast<GLint>(mip_level),
            GL_TRUE,
            0,
            to_gl_access(access),
            info.internal_format
        );
    }

    void TextureCube::allocate() {
        if (spec_.size == 0 || spec_.format == TextureFormat::None) {
            CORE_ERROR("[TextureCube] Invalid specification (size={})", spec_.size);
            return;
        }

        const CubeGLFormatInfo info = to_gl_format(spec_.format);
        mip_levels_ = spec_.generate_mipmaps ? std::bit_width(spec_.size) : 1u;

        glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &renderer_id_);
        glTextureStorage2D(
            renderer_id_,
            static_cast<GLsizei>(mip_levels_),
            info.internal_format,
            static_cast<GLsizei>(spec_.size),
            static_cast<GLsizei>(spec_.size)
        );

        const GLint min_filter = (spec_.min_filter == TextureFilter::Nearest)
                                 ? (mip_levels_ > 1 ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST)
                                 : (mip_levels_ > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        const GLint mag_filter = (spec_.mag_filter == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;

        glTextureParameteri(renderer_id_, GL_TEXTURE_MIN_FILTER, min_filter);
        glTextureParameteri(renderer_id_, GL_TEXTURE_MAG_FILTER, mag_filter);
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(renderer_id_, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    }

    void TextureCube::release() {
        if (renderer_id_ != 0) {
            glDeleteTextures(1, &renderer_id_);
            renderer_id_ = 0;
        }
        mip_levels_ = 1;
    }
}
