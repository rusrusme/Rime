//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <filesystem>

#include "render/RenderTypes.hpp"

namespace engine {
    struct TextureSpec {
        uint32_t width           = 1;
        uint32_t height          = 1;
        TextureFormat format     = TextureFormat::RGBA8;
        TextureFilter min_filter = TextureFilter::Linear;
        TextureFilter mag_filter = TextureFilter::Linear;
        TextureWrap wrap_s       = TextureWrap::Repeat;
        TextureWrap wrap_t       = TextureWrap::Repeat;
        bool generate_mipmaps    = true;
        float max_anisotropy     = 8.0f;
    };

    class Texture2D {
    public:
        Texture2D() = default;
        explicit Texture2D(const TextureSpec& spec);
        Texture2D(const TextureSpec& spec, const void* data, size_t size);
        explicit Texture2D(const std::filesystem::path& filepath, TextureSpec spec = {}, bool flip_y = true);
        ~Texture2D();

        Texture2D(const Texture2D&)            = delete;
        Texture2D& operator=(const Texture2D&) = delete;
        Texture2D(Texture2D&& other) noexcept;
        Texture2D& operator=(Texture2D&& other) noexcept;

        void set_data(const void* data, size_t size);
        void bind(uint32_t slot = 0) const;

        [[nodiscard]] uint32_t renderer_id() const { return renderer_id_; }
        [[nodiscard]] uint32_t width() const { return spec_.width; }
        [[nodiscard]] uint32_t height() const { return spec_.height; }
        [[nodiscard]] uint32_t mip_levels() const { return mip_levels_; }
        [[nodiscard]] const TextureSpec& spec() const { return spec_; }
        [[nodiscard]] bool valid() const { return renderer_id_ != 0; }

    private:
        void allocate();
        void release();

        uint32_t renderer_id_ = 0;
        uint32_t mip_levels_  = 1;
        TextureSpec spec_{};
    };
}