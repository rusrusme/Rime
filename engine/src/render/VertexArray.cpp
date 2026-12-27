//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/VertexArray.hpp"

#include <utility>
#include <glad/glad.h>

#include "core/Assertions.hpp"
#include "render/Buffer.hpp"

namespace engine {
    namespace {
        GLenum to_gl_base_type(const ShaderDataType type) {
            switch (type) {
                case ShaderDataType::Float:
                case ShaderDataType::Float2:
                case ShaderDataType::Float3:
                case ShaderDataType::Float4:
                case ShaderDataType::Mat3:
                case ShaderDataType::Mat4: return GL_FLOAT;
                case ShaderDataType::Int:
                case ShaderDataType::Int2:
                case ShaderDataType::Int3:
                case ShaderDataType::Int4: return GL_INT;
                case ShaderDataType::UInt:
                case ShaderDataType::UInt2:
                case ShaderDataType::UInt3:
                case ShaderDataType::UInt4: return GL_UNSIGNED_INT;
                case ShaderDataType::Bool: return GL_UNSIGNED_BYTE;
                case ShaderDataType::None: break;
            }
            CORE_ASSERT(false, "Unknown ShaderDataType");
            return 0;
        }
    }

    VertexArray::VertexArray(const BufferLayout& layout) {
        glCreateVertexArrays(1, &renderer_id_);
        add_stream(layout, 0, 0);
    }

    VertexArray::~VertexArray() {
        release();
    }

    VertexArray::VertexArray(VertexArray&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          next_attrib_index_(std::exchange(other.next_attrib_index_, 0)),
          binding_strides_(std::move(other.binding_strides_)) {}

    VertexArray& VertexArray::operator=(VertexArray&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_       = std::exchange(other.renderer_id_, 0);
            next_attrib_index_ = std::exchange(other.next_attrib_index_, 0);
            binding_strides_   = std::move(other.binding_strides_);
        }
        return *this;
    }

    VertexArray VertexArray::create(const std::initializer_list<VertexStream> streams) {
        return create(std::span<const VertexStream>(streams.begin(), streams.size()));
    }

    VertexArray VertexArray::create(const std::span<const VertexStream> streams) {
        VertexArray vao = create_empty();
        for (const auto& stream : streams) {
            vao.add_stream(stream.layout, stream.binding_index, stream.divisor);
        }
        return vao;
    }

    VertexArray VertexArray::create_empty() {
        VertexArray vao;
        glCreateVertexArrays(1, &vao.renderer_id_);
        return vao;
    }

    void VertexArray::add_stream(const BufferLayout& layout, const uint32_t binding_index, const uint32_t divisor) {
        CORE_ASSERT(renderer_id_ != 0, "Cannot add stream to an invalid VertexArray");
        CORE_ASSERT(layout.stride() > 0, "Cannot add an empty BufferLayout to VertexArray");

        if (binding_index >= binding_strides_.size()) {
            binding_strides_.resize(binding_index + 1, 0);
        }
        CORE_ASSERT(binding_strides_[binding_index] == 0, "VertexArray binding index is already configured");
        binding_strides_[binding_index] = layout.stride();

        for (const auto& element : layout) {
            const GLenum gl_type = to_gl_base_type(element.type);
            const auto count     = static_cast<GLint>(element.component_count());

            if (element.is_matrix()) {
                const size_t col_stride = sizeof(float) * static_cast<size_t>(count);
                for (GLint col = 0; col < count; ++col) {
                    glEnableVertexArrayAttrib(renderer_id_, next_attrib_index_);
                    glVertexArrayAttribFormat(
                        renderer_id_,
                        next_attrib_index_,
                        count,
                        gl_type,
                        element.normalized ? GL_TRUE : GL_FALSE,
                        static_cast<GLuint>(element.offset + col_stride * static_cast<size_t>(col))
                    );
                    glVertexArrayAttribBinding(renderer_id_, next_attrib_index_, binding_index);
                    ++next_attrib_index_;
                }
            }
            else if (element.is_integer()) {
                glEnableVertexArrayAttrib(renderer_id_, next_attrib_index_);
                glVertexArrayAttribIFormat(
                    renderer_id_,
                    next_attrib_index_,
                    count,
                    gl_type,
                    static_cast<GLuint>(element.offset)
                );
                glVertexArrayAttribBinding(renderer_id_, next_attrib_index_, binding_index);
                ++next_attrib_index_;
            }
            else {
                glEnableVertexArrayAttrib(renderer_id_, next_attrib_index_);
                glVertexArrayAttribFormat(
                    renderer_id_,
                    next_attrib_index_,
                    count,
                    gl_type,
                    element.normalized ? GL_TRUE : GL_FALSE,
                    static_cast<GLuint>(element.offset)
                );
                glVertexArrayAttribBinding(renderer_id_, next_attrib_index_, binding_index);
                ++next_attrib_index_;
            }
        }

        glVertexArrayBindingDivisor(renderer_id_, binding_index, divisor);
    }

    void VertexArray::bind() const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid VertexArray");
        glBindVertexArray(renderer_id_);
    }

    void VertexArray::bind_vertex_buffer(const Buffer& buffer, const uint32_t binding_index, const size_t offset) const {
        CORE_ASSERT(renderer_id_ != 0 && buffer.valid(), "Cannot bind invalid VAO or vertex buffer");
        CORE_ASSERT(binding_index < binding_strides_.size() && binding_strides_[binding_index] > 0,
                    "VertexArray binding index was not configured");
        glVertexArrayVertexBuffer(
            renderer_id_,
            binding_index,
            buffer.renderer_id(),
            static_cast<GLintptr>(offset),
            static_cast<GLsizei>(binding_strides_[binding_index])
        );
    }

    void VertexArray::bind_index_buffer(const Buffer& buffer) const {
        CORE_ASSERT(renderer_id_ != 0 && buffer.valid(), "Cannot bind invalid VAO or index buffer");
        glVertexArrayElementBuffer(renderer_id_, buffer.renderer_id());
    }

    void VertexArray::release() {
        if (renderer_id_ != 0) {
            glDeleteVertexArrays(1, &renderer_id_);
            renderer_id_ = 0;
        }
        next_attrib_index_ = 0;
        binding_strides_.clear();
    }
}
