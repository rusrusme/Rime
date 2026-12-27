//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <vector>

#include "render/RenderTypes.hpp"

namespace engine {
    struct FramebufferSpec {
        uint32_t width   = 0;
        uint32_t height  = 0;
        uint32_t samples = 1;
        std::vector<TextureFormat> attachments;
    };

    class Framebuffer {
    public:
        Framebuffer() = default;
        explicit Framebuffer(FramebufferSpec spec);
        ~Framebuffer();

        Framebuffer(const Framebuffer&)            = delete;
        Framebuffer& operator=(const Framebuffer&) = delete;
        Framebuffer(Framebuffer&& other) noexcept;
        Framebuffer& operator=(Framebuffer&& other) noexcept;

        void bind() const;
        static void unbind();

        void resize(uint32_t width, uint32_t height);

        void clear_color(uint32_t index, float r, float g, float b, float a) const;
        void clear_depth(float depth = 1.0f) const;
        void blit_to_screen(uint32_t target_width, uint32_t target_height, uint32_t color_index = 0) const;

        [[nodiscard]] uint32_t renderer_id() const { return renderer_id_; }
        [[nodiscard]] uint32_t color_attachment_id(uint32_t index = 0) const;
        [[nodiscard]] uint32_t color_attachment_count() const { return static_cast<uint32_t>(color_attachments_.size()); }
        [[nodiscard]] uint32_t depth_attachment_id() const { return depth_attachment_; }
        [[nodiscard]] uint32_t width() const { return spec_.width; }
        [[nodiscard]] uint32_t height() const { return spec_.height; }
        [[nodiscard]] const FramebufferSpec& spec() const { return spec_; }
        [[nodiscard]] bool valid() const { return renderer_id_ != 0; }

    private:
        void invalidate();
        void release();

        uint32_t renderer_id_ = 0;
        FramebufferSpec spec_{};
        std::vector<uint32_t> color_attachments_;
        uint32_t depth_attachment_ = 0;
    };
}