//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>

#include "render/RenderTypes.hpp"

namespace engine {
    struct TextureSpec {
        uint32_t width = 1;
        uint32_t height = 1;
        uint32_t layers = 1;
        uint32_t samples = 1;
        TextureFormat format = TextureFormat::RGBA8;
        TextureFilter min_filter = TextureFilter::Linear;
        TextureFilter mag_filter = TextureFilter::Linear;
        TextureWrap wrap_s = TextureWrap::Repeat;
        TextureWrap wrap_t = TextureWrap::Repeat;
        std::array<float, 4> border_color{1.0f, 1.0f, 1.0f, 1.0f};
        bool generate_mipmaps = true;
        bool depth_compare = false; // Enables hardware PCF (sampler2DShadow) for depth formats
        float max_anisotropy = 8.0f;
    };

    class Texture2D {
    public:
        Texture2D() = default;
        explicit Texture2D(const TextureSpec& spec);
        Texture2D(const TextureSpec& spec, const void* data, size_t size);
        explicit Texture2D(const std::filesystem::path& filepath, TextureSpec spec = {}, bool flip_y = true);
        ~Texture2D();

        Texture2D(const Texture2D&) = delete;
        Texture2D& operator=(const Texture2D&) = delete;
        Texture2D(Texture2D&& other) noexcept;
        Texture2D& operator=(Texture2D&& other) noexcept;

        void set_data(const void* data, size_t size);
        void set_sub_data(uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void* data, size_t size);
        void generate_mipmaps() const;

        void bind(uint32_t slot = 0) const;
        void bind_image(uint32_t unit, ImageAccess access, uint32_t mip_level = 0) const;

        [[nodiscard]] uint32_t renderer_id() const noexcept { return renderer_id_; }
        [[nodiscard]] uint32_t width() const noexcept { return spec_.width; }
        [[nodiscard]] uint32_t height() const noexcept { return spec_.height; }
        [[nodiscard]] uint32_t layers() const noexcept { return spec_.layers; }
        [[nodiscard]] bool is_array() const noexcept { return spec_.layers > 1; }
        [[nodiscard]] uint32_t samples() const noexcept { return spec_.samples; }
        [[nodiscard]] uint32_t mip_levels() const noexcept { return mip_levels_; }
        [[nodiscard]] bool is_multisampled() const noexcept { return spec_.samples > 1; }
        [[nodiscard]] const TextureSpec& spec() const noexcept { return spec_; }
        [[nodiscard]] bool valid() const noexcept { return renderer_id_ != 0; }

    private:
        void allocate();
        void release();

        uint32_t renderer_id_ = 0;
        uint32_t mip_levels_ = 1;
        TextureSpec spec_{};
    };
}
