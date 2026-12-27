//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

#include "render/BufferLayout.hpp"

namespace engine {
    class Buffer;

    struct VertexStream {
        BufferLayout layout;
        uint32_t binding_index = 0;
        uint32_t divisor       = 0; // 0 = per-vertex, 1 = per-instance
    };

    class VertexArray {
    public:
        VertexArray() = default;
        explicit VertexArray(const BufferLayout& layout);
        ~VertexArray();

        VertexArray(const VertexArray&)            = delete;
        VertexArray& operator=(const VertexArray&) = delete;
        VertexArray(VertexArray&& other) noexcept;
        VertexArray& operator=(VertexArray&& other) noexcept;

        // Multi-stream / instanced VAO builder
        [[nodiscard]] static VertexArray create(std::initializer_list<VertexStream> streams);
        [[nodiscard]] static VertexArray create(std::span<const VertexStream> streams);

        // Attribute-less VAO for bufferless draws (e.g. fullscreen triangle using gl_VertexID)
        [[nodiscard]] static VertexArray create_empty();

        void add_stream(const BufferLayout& layout, uint32_t binding_index, uint32_t divisor = 0);

        void bind() const;
        void bind_vertex_buffer(const Buffer& buffer, uint32_t binding_index = 0, size_t offset = 0) const;
        void bind_index_buffer(const Buffer& buffer) const;

        [[nodiscard]] uint32_t renderer_id() const noexcept { return renderer_id_; }
        [[nodiscard]] uint32_t attribute_count() const noexcept { return next_attrib_index_; }
        [[nodiscard]] bool valid() const noexcept { return renderer_id_ != 0; }

    private:
        void release();

        uint32_t renderer_id_       = 0;
        uint32_t next_attrib_index_ = 0;
        std::vector<uint32_t> binding_strides_;
    };
}
