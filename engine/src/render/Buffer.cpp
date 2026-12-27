//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/Buffer.hpp"

#include <utility>
#include <glad/glad.h>

#include "core/Assertions.hpp"

namespace engine {
    Buffer::Buffer(size_t size, const void* data, BufferUsage usage)
        : size_(size), usage_(usage) {
        if (size_ == 0) return;

        CORE_ASSERT(data != nullptr || usage_ == BufferUsage::Dynamic,
                    "Static buffer must be initialized with data");

        const GLbitfield flags = usage_ == BufferUsage::Dynamic ? GL_DYNAMIC_STORAGE_BIT : 0;

        glCreateBuffers(1, &renderer_id_);
        glNamedBufferStorage(renderer_id_, static_cast<GLsizeiptr>(size_), data, flags);
    }

    Buffer::~Buffer() {
        if (renderer_id_ != 0) {
            glDeleteBuffers(1, &renderer_id_);
        }
    }

    Buffer::Buffer(Buffer&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          size_(std::exchange(other.size_, 0)),
          usage_(other.usage_) {}

    Buffer& Buffer::operator=(Buffer&& other) noexcept {
        if (this != &other) {
            if (renderer_id_ != 0) {
                glDeleteBuffers(1, &renderer_id_);
            }
            renderer_id_ = std::exchange(other.renderer_id_, 0);
            size_        = std::exchange(other.size_, 0);
            usage_       = other.usage_;
        }
        return *this;
    }

    void Buffer::set_data(const void* data, size_t size, size_t offset) {
        CORE_ASSERT(renderer_id_ != 0, "Cannot upload to an invalid buffer");
        CORE_ASSERT(usage_ == BufferUsage::Dynamic, "Cannot update a static buffer");
        CORE_ASSERT(offset + size <= size_, "Buffer upload out of bounds");

        glNamedBufferSubData(renderer_id_, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), data);
    }

    void Buffer::bind_uniform(uint32_t binding) const {
        CORE_ASSERT(renderer_id_ != 0);
        glBindBufferBase(GL_UNIFORM_BUFFER, binding, renderer_id_);
    }

    void Buffer::bind_storage(uint32_t binding) const {
        CORE_ASSERT(renderer_id_ != 0);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, renderer_id_);
    }
}