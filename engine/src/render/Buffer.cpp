//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/Buffer.hpp"

#include <cstring>
#include <utility>
#include <glad/glad.h>

#include "core/Assertions.hpp"

namespace engine {
    Buffer::Buffer(const size_t size, const void* data, const BufferUsage usage)
        : size_(size), usage_(usage) {
        if (size_ == 0) return;

        CORE_ASSERT(data != nullptr || usage_ != BufferUsage::Static,
                    "Static buffer must be initialized with data");

        GLbitfield flags = 0;
        switch (usage_) {
            case BufferUsage::Static:
                flags = 0;
                break;
            case BufferUsage::Dynamic:
                flags = GL_DYNAMIC_STORAGE_BIT;
                break;
            case BufferUsage::Persistent:
                flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
                break;
        }

        glCreateBuffers(1, &renderer_id_);
        glNamedBufferStorage(renderer_id_, static_cast<GLsizeiptr>(size_), data, flags);

        if (usage_ == BufferUsage::Persistent) {
            mapped_ptr_ = glMapNamedBufferRange(
                renderer_id_,
                0,
                static_cast<GLsizeiptr>(size_),
                GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT
            );
            CORE_ASSERT(mapped_ptr_ != nullptr, "Failed to persistently map buffer");
        }
    }

    Buffer::~Buffer() {
        release();
    }

    Buffer::Buffer(Buffer&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          size_(std::exchange(other.size_, 0)),
          usage_(other.usage_),
          mapped_ptr_(std::exchange(other.mapped_ptr_, nullptr)) {}

    Buffer& Buffer::operator=(Buffer&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_ = std::exchange(other.renderer_id_, 0);
            size_        = std::exchange(other.size_, 0);
            usage_       = other.usage_;
            mapped_ptr_  = std::exchange(other.mapped_ptr_, nullptr);
        }
        return *this;
    }

    void Buffer::set_data(const void* data, const size_t size, const size_t offset) {
        if (size == 0) return;

        CORE_ASSERT(renderer_id_ != 0, "Cannot upload to an invalid buffer");
        CORE_ASSERT(data != nullptr, "Buffer upload source is null");
        CORE_ASSERT(usage_ != BufferUsage::Static, "Cannot update a static buffer");
        CORE_ASSERT(offset + size <= size_, "Buffer upload out of bounds");

        if (usage_ == BufferUsage::Persistent) {
            std::memcpy(static_cast<uint8_t*>(mapped_ptr_) + offset, data, size);
        }
        else {
            glNamedBufferSubData(renderer_id_, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), data);
        }
    }

    void Buffer::get_data(void* dst, const size_t size, const size_t offset) const {
        if (size == 0) return;

        CORE_ASSERT(renderer_id_ != 0, "Cannot read from an invalid buffer");
        CORE_ASSERT(dst != nullptr, "Buffer read destination is null");
        CORE_ASSERT(offset + size <= size_, "Buffer read out of bounds");

        glGetNamedBufferSubData(renderer_id_, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), dst);
    }

    void Buffer::copy_to(const Buffer& dst, const size_t size, const size_t src_offset, const size_t dst_offset) const {
        if (size == 0) return;

        CORE_ASSERT(renderer_id_ != 0 && dst.valid(), "Cannot copy between invalid buffers");
        CORE_ASSERT(src_offset + size <= size_, "Source copy range out of bounds");
        CORE_ASSERT(dst_offset + size <= dst.size_, "Destination copy range out of bounds");

        glCopyNamedBufferSubData(
            renderer_id_, dst.renderer_id_,
            static_cast<GLintptr>(src_offset),
            static_cast<GLintptr>(dst_offset),
            static_cast<GLsizeiptr>(size)
        );
    }

    void Buffer::bind_uniform(const uint32_t binding) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid uniform buffer");
        glBindBufferBase(GL_UNIFORM_BUFFER, binding, renderer_id_);
    }

    void Buffer::bind_uniform_range(const uint32_t binding, const size_t offset, const size_t size) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid uniform buffer range");
        CORE_ASSERT(size > 0 && offset + size <= size_, "Uniform buffer range out of bounds");
        glBindBufferRange(
            GL_UNIFORM_BUFFER, binding, renderer_id_,
            static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size)
        );
    }

    void Buffer::bind_storage(const uint32_t binding) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid storage buffer");
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, renderer_id_);
    }

    void Buffer::bind_storage_range(const uint32_t binding, const size_t offset, const size_t size) const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid storage buffer range");
        CORE_ASSERT(size > 0 && offset + size <= size_, "Storage buffer range out of bounds");
        glBindBufferRange(
            GL_SHADER_STORAGE_BUFFER, binding, renderer_id_,
            static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size)
        );
    }

    void Buffer::release() {
        if (renderer_id_ != 0) {
            if (mapped_ptr_ != nullptr) {
                glUnmapNamedBuffer(renderer_id_);
                mapped_ptr_ = nullptr;
            }
            glDeleteBuffers(1, &renderer_id_);
            renderer_id_ = 0;
        }
        size_ = 0;
    }
}
