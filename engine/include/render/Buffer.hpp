//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>

namespace engine {
    enum class BufferUsage : uint8_t {
        Static, // Immutable after upload
        Dynamic // Updatable via set_data()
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

        void bind_uniform(uint32_t binding) const;
        void bind_storage(uint32_t binding) const;

        [[nodiscard]] uint32_t renderer_id() const { return renderer_id_; }
        [[nodiscard]] size_t size() const { return size_; }
        [[nodiscard]] bool valid() const { return renderer_id_ != 0; }

    private:
        uint32_t renderer_id_ = 0;
        size_t size_          = 0;
        BufferUsage usage_    = BufferUsage::Dynamic;
    };
}