//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/VertexArray.hpp"

#include <utility>
#include <glad/glad.h>

#include "core/Assertions.hpp"
#include "render/Buffer.hpp"
#include "render/BufferLayout.hpp"

namespace engine {
    namespace {
        GLenum to_gl_base_type(const ShaderDataType type) {
            switch (type) {
                case ShaderDataType::Float :
                case ShaderDataType::Float2 :
                case ShaderDataType::Float3 :
                case ShaderDataType::Float4 :
                case ShaderDataType::Mat3 :
                case ShaderDataType::Mat4 : return GL_FLOAT;
                case ShaderDataType::Int :
                case ShaderDataType::Int2 :
                case ShaderDataType::Int3 :
                case ShaderDataType::Int4 : return GL_INT;
                case ShaderDataType::Bool : return GL_UNSIGNED_BYTE;
                case ShaderDataType::None : break;
            }
            CORE_ASSERT(false, "Unknown ShaderDataType");
            return 0;
        }
    }

    VertexArray::VertexArray(const BufferLayout& layout)
        : stride_(layout.stride()) {
        glCreateVertexArrays(1, &renderer_id_);

        uint32_t attrib_index = 0;
        for (const auto& element : layout) {
            const GLenum gl_type = to_gl_base_type(element.type);
            const auto count = static_cast<GLint>(element.component_count());

            if (element.is_matrix()) {
                const size_t col_stride = sizeof(float) * static_cast<size_t>(count);
                for (GLint col = 0; col < count; ++col) {
                    glEnableVertexArrayAttrib(renderer_id_, attrib_index);
                    glVertexArrayAttribFormat(
                        renderer_id_,
                        attrib_index,
                        count,
                        gl_type,
                        element.normalized ? GL_TRUE : GL_FALSE,
                        static_cast<GLuint>(element.offset + col_stride * static_cast<size_t>(col))
                    );
                    glVertexArrayAttribBinding(renderer_id_, attrib_index, 0);
                    ++attrib_index;
                }
            }
            else if (element.is_integer()) {
                glEnableVertexArrayAttrib(renderer_id_, attrib_index);
                glVertexArrayAttribIFormat(
                    renderer_id_,
                    attrib_index,
                    count,
                    gl_type,
                    static_cast<GLuint>(element.offset)
                );
                glVertexArrayAttribBinding(renderer_id_, attrib_index, 0);
                ++attrib_index;
            }
            else {
                glEnableVertexArrayAttrib(renderer_id_, attrib_index);
                glVertexArrayAttribFormat(
                    renderer_id_,
                    attrib_index,
                    count,
                    gl_type,
                    element.normalized ? GL_TRUE : GL_FALSE,
                    static_cast<GLuint>(element.offset)
                );
                glVertexArrayAttribBinding(renderer_id_, attrib_index, 0);
                ++attrib_index;
            }
        }
    }

    VertexArray::~VertexArray() {
        if (renderer_id_ != 0) {
            glDeleteVertexArrays(1, &renderer_id_);
        }
    }

    VertexArray::VertexArray(VertexArray&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          stride_(std::exchange(other.stride_, 0)) {}

    VertexArray& VertexArray::operator=(VertexArray&& other) noexcept {
        if (this != &other) {
            if (renderer_id_ != 0) {
                glDeleteVertexArrays(1, &renderer_id_);
            }
            renderer_id_ = std::exchange(other.renderer_id_, 0);
            stride_ = std::exchange(other.stride_, 0);
        }
        return *this;
    }

    void VertexArray::bind() const {
        CORE_ASSERT(renderer_id_ != 0);
        glBindVertexArray(renderer_id_);
    }

    void VertexArray::bind_vertex_buffer(const Buffer& buffer, uint32_t binding_index, size_t offset) const {
        CORE_ASSERT(renderer_id_ != 0 && buffer.valid());
        glVertexArrayVertexBuffer(
            renderer_id_,
            binding_index,
            buffer.renderer_id(),
            static_cast<GLintptr>(offset),
            static_cast<GLsizei>(stride_)
        );
    }

    void VertexArray::bind_index_buffer(const Buffer& buffer) const {
        CORE_ASSERT(renderer_id_ != 0 && buffer.valid());
        glVertexArrayElementBuffer(renderer_id_, buffer.renderer_id());
    }
}
