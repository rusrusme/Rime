//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstddef>
#include <cstdint>

namespace engine {
    enum class BufferUsage : uint8_t {
        Static,    // Immutable GPU-only storage after initial upload
        Dynamic,   // Updatable via set_data()
        Persistent // Persistently mapped coherent write-only buffer (zero-copy CPU writes)
    };

    class Buffer {
    public:
        Buffer() = default;
        Buffer(size_t size, const void* data = nullptr, BufferUsage usage = BufferUsage::Dynamic);
        ~Buffer();

        Buffer(const Buffer&)            = delete;
        Buffer& operator=(const Buffer&) = delete;
        Buffer(Buffer&& other) noexcept;
        Buffer& operator=(Buffer&& other) noexcept;

        void set_data(const void* data, size_t size, size_t offset = 0);
        void get_data(void* dst, size_t size, size_t offset = 0) const;
        void copy_to(const Buffer& dst, size_t size, size_t src_offset = 0, size_t dst_offset = 0) const;

        void bind_uniform(uint32_t binding) const;
        void bind_uniform_range(uint32_t binding, size_t offset, size_t size) const;
        void bind_storage(uint32_t binding) const;
        void bind_storage_range(uint32_t binding, size_t offset, size_t size) const;

        // Returns non-null pointer only for BufferUsage::Persistent buffers
        [[nodiscard]] void* mapped_data() noexcept { return mapped_ptr_; }
        [[nodiscard]] const void* mapped_data() const noexcept { return mapped_ptr_; }

        [[nodiscard]] uint32_t renderer_id() const noexcept { return renderer_id_; }
        [[nodiscard]] size_t size() const noexcept { return size_; }
        [[nodiscard]] BufferUsage usage() const noexcept { return usage_; }
        [[nodiscard]] bool valid() const noexcept { return renderer_id_ != 0; }

    private:
        void release();

        uint32_t renderer_id_ = 0;
        size_t size_          = 0;
        BufferUsage usage_    = BufferUsage::Dynamic;
        void* mapped_ptr_     = nullptr;
    };
}
