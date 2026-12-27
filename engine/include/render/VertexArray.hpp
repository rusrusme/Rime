//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>

namespace engine {
    class Buffer;
    class BufferLayout;

    class VertexArray {
    public:
        VertexArray() = default;
        explicit VertexArray(const BufferLayout& layout);
        ~VertexArray();

        VertexArray(const VertexArray&)            = delete;
        VertexArray& operator=(const VertexArray&) = delete;
        VertexArray(VertexArray&& other) noexcept;
        VertexArray& operator=(VertexArray&& other) noexcept;

        void bind() const;
        void bind_vertex_buffer(const Buffer& buffer, uint32_t binding_index = 0, size_t offset = 0) const;
        void bind_index_buffer(const Buffer& buffer) const;

        [[nodiscard]] uint32_t renderer_id() const { return renderer_id_; }
        [[nodiscard]] bool valid() const { return renderer_id_ != 0; }

    private:
        uint32_t renderer_id_ = 0;
        uint32_t stride_      = 0;
    };
}