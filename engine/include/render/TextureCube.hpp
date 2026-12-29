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
    struct TextureCubeSpec {
        uint32_t size            = 1;
        TextureFormat format     = TextureFormat::RGBA16F;
        TextureFilter min_filter = TextureFilter::Linear;
        TextureFilter mag_filter = TextureFilter::Linear;
        bool generate_mipmaps    = true;
    };

    class TextureCube {
    public:
        TextureCube() = default;
        explicit TextureCube(const TextureCubeSpec& spec);
        // Face order: +X, -X, +Y, -Y, +Z, -Z
        explicit TextureCube(const std::array<std::filesystem::path, 6>& face_paths, TextureCubeSpec spec = {});
        ~TextureCube();

        TextureCube(const TextureCube&)            = delete;
        TextureCube& operator=(const TextureCube&) = delete;
        TextureCube(TextureCube&& other) noexcept;
        TextureCube& operator=(TextureCube&& other) noexcept;

        void set_face_data(uint32_t face_index, const void* data, size_t size);
        void generate_mipmaps() const;

        void bind(uint32_t slot = 0) const;
        // Binds all 6 faces as a layered imageCube for compute shaders
        void bind_image(uint32_t unit, ImageAccess access, uint32_t mip_level = 0) const;

        [[nodiscard]] uint32_t renderer_id() const noexcept { return renderer_id_; }
        [[nodiscard]] bool valid() const noexcept { return renderer_id_ != 0; }
        [[nodiscard]] const TextureCubeSpec& spec() const noexcept { return spec_; }
        [[nodiscard]] uint32_t size() const noexcept { return spec_.size; }
        [[nodiscard]] uint32_t mip_levels() const noexcept { return mip_levels_; }

    private:
        void allocate();
        void release();

        uint32_t renderer_id_ = 0;
        uint32_t mip_levels_  = 1;
        TextureCubeSpec spec_{};
    };
}