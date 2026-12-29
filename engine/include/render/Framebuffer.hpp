//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <vector>

#include "render/RenderTypes.hpp"
#include "render/Texture.hpp"

namespace engine {
    struct FramebufferSpec {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t layers = 1;
        uint32_t samples = 1;
        bool depth_compare = false; // Enables hardware PCF on depth attachment (shadow maps)
        std::vector<TextureFormat> attachments;
    };

    class Framebuffer {
    public:
        Framebuffer() = default;
        explicit Framebuffer(FramebufferSpec spec);
        ~Framebuffer();

        Framebuffer(const Framebuffer&) = delete;
        Framebuffer& operator=(const Framebuffer&) = delete;
        Framebuffer(Framebuffer&& other) noexcept;
        Framebuffer& operator=(Framebuffer&& other) noexcept;

        void bind() const;
        void bind_layer(uint32_t layer) const;
        static void unbind();

        void resize(uint32_t width, uint32_t height);

        void clear_color(uint32_t index, float r, float g, float b, float a) const;
        void clear_color_uint(uint32_t index, uint32_t value) const;
        void clear_depth(float depth = 1.0f) const;
        void clear_depth_stencil(float depth = 1.0f, int32_t stencil = 0) const;

        // CPU readback for single-sampled R32_UINT picking buffers (y=0 is bottom in GL coords)
        [[nodiscard]] uint32_t read_pixel_uint(uint32_t color_index, uint32_t x, uint32_t y) const;

        // Blit or resolve MSAA into another Framebuffer
        void blit_to(const Framebuffer& target,
                     ClearFlags mask = ClearFlags::Color,
                     uint32_t src_color_index = 0,
                     uint32_t dst_color_index = 0,
                     TextureFilter filter = TextureFilter::Linear) const;

        void blit_to_screen(uint32_t target_width,
                            uint32_t target_height,
                            uint32_t color_index = 0,
                            TextureFilter filter = TextureFilter::Nearest) const;

        [[nodiscard]] uint32_t renderer_id() const noexcept { return renderer_id_; }
        [[nodiscard]] const Texture2D& color_attachment(uint32_t index = 0) const;
        [[nodiscard]] const Texture2D& depth_attachment() const noexcept { return depth_attachment_; }
        [[nodiscard]] bool has_depth_attachment() const noexcept { return depth_attachment_.valid(); }

        // Convenience ID accessors (e.g. for ImGui::Image)
        [[nodiscard]] uint32_t color_attachment_id(uint32_t index = 0) const;
        [[nodiscard]] uint32_t color_attachment_count() const noexcept { return static_cast<uint32_t>(color_attachments_.size()); }
        [[nodiscard]] uint32_t depth_attachment_id() const noexcept { return depth_attachment_.renderer_id(); }

        [[nodiscard]] uint32_t width() const noexcept { return spec_.width; }
        [[nodiscard]] uint32_t height() const noexcept { return spec_.height; }
        [[nodiscard]] const FramebufferSpec& spec() const noexcept { return spec_; }
        [[nodiscard]] bool valid() const noexcept { return renderer_id_ != 0; }

    private:
        void invalidate();
        void release();
        void apply_draw_buffers() const;

        uint32_t renderer_id_ = 0;
        FramebufferSpec spec_{};
        std::vector<Texture2D> color_attachments_;
        Texture2D depth_attachment_;
    };
}
