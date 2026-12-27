//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <vector>

namespace engine {
    enum class ShaderDataType : uint8_t {
        None = 0,
        Float, Float2, Float3, Float4,
        Mat3, Mat4,
        Int, Int2, Int3, Int4,
        UInt, UInt2, UInt3, UInt4,
        Bool
    };

    constexpr uint32_t shader_data_type_size(const ShaderDataType type) {
        switch (type) {
            case ShaderDataType::Float: return 4;
            case ShaderDataType::Float2: return 4 * 2;
            case ShaderDataType::Float3: return 4 * 3;
            case ShaderDataType::Float4: return 4 * 4;
            case ShaderDataType::Mat3: return 4 * 3 * 3;
            case ShaderDataType::Mat4: return 4 * 4 * 4;
            case ShaderDataType::Int: return 4;
            case ShaderDataType::Int2: return 4 * 2;
            case ShaderDataType::Int3: return 4 * 3;
            case ShaderDataType::Int4: return 4 * 4;
            case ShaderDataType::UInt: return 4;
            case ShaderDataType::UInt2: return 4 * 2;
            case ShaderDataType::UInt3: return 4 * 3;
            case ShaderDataType::UInt4: return 4 * 4;
            case ShaderDataType::Bool: return 1;
            case ShaderDataType::None: break;
        }
        return 0;
    }

    struct BufferElement {
        std::string_view name;
        ShaderDataType type = ShaderDataType::None;
        uint32_t size       = 0;
        size_t offset       = 0;
        bool normalized     = false;

        BufferElement() = default;

        constexpr BufferElement(const ShaderDataType type, const std::string_view name, const bool normalized = false)
            : name(name), type(type), size(shader_data_type_size(type)), normalized(normalized) {}

        [[nodiscard]] constexpr uint32_t component_count() const {
            switch (type) {
                case ShaderDataType::Float: return 1;
                case ShaderDataType::Float2: return 2;
                case ShaderDataType::Float3: return 3;
                case ShaderDataType::Float4: return 4;
                case ShaderDataType::Mat3: return 3; // 3 columns of vec3
                case ShaderDataType::Mat4: return 4; // 4 columns of vec4
                case ShaderDataType::Int: return 1;
                case ShaderDataType::Int2: return 2;
                case ShaderDataType::Int3: return 3;
                case ShaderDataType::Int4: return 4;
                case ShaderDataType::UInt: return 1;
                case ShaderDataType::UInt2: return 2;
                case ShaderDataType::UInt3: return 3;
                case ShaderDataType::UInt4: return 4;
                case ShaderDataType::Bool: return 1;
                case ShaderDataType::None: break;
            }
            return 0;
        }

        [[nodiscard]] constexpr bool is_matrix() const {
            return type == ShaderDataType::Mat3 || type == ShaderDataType::Mat4;
        }

        [[nodiscard]] constexpr bool is_integer() const {
            switch (type) {
                case ShaderDataType::Int:
                case ShaderDataType::Int2:
                case ShaderDataType::Int3:
                case ShaderDataType::Int4:
                case ShaderDataType::UInt:
                case ShaderDataType::UInt2:
                case ShaderDataType::UInt3:
                case ShaderDataType::UInt4:
                case ShaderDataType::Bool: return true;
                default: return false;
            }
        }
    };

    class BufferLayout {
    public:
        BufferLayout() = default;

        BufferLayout(std::initializer_list<BufferElement> elements)
            : elements_(elements) {
            calculate_offsets_and_stride();
        }

        [[nodiscard]] uint32_t stride() const { return stride_; }
        [[nodiscard]] const std::vector<BufferElement>& elements() const { return elements_; }

        [[nodiscard]] auto begin() { return elements_.begin(); }
        [[nodiscard]] auto end() { return elements_.end(); }
        [[nodiscard]] auto begin() const { return elements_.begin(); }
        [[nodiscard]] auto end() const { return elements_.end(); }

    private:
        void calculate_offsets_and_stride() {
            size_t offset = 0;
            stride_       = 0;
            for (auto& element : elements_) {
                element.offset = offset;
                offset         += element.size;
                stride_        += element.size;
            }
        }

        std::vector<BufferElement> elements_;
        uint32_t stride_ = 0;
    };
}
