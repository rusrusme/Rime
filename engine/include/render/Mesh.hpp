//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <filesystem>
#include <vector>
#include <glm/glm.hpp>

#include "math/AABB.hpp"
#include "render/Buffer.hpp"
#include "render/BufferLayout.hpp"
#include "render/Material.hpp"

namespace engine {
    struct Vertex {
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f};
        glm::vec2 uv{0.0f};
        glm::vec4 tangent{0.0f};

        static BufferLayout layout() {
            return {
                {ShaderDataType::Float3, "a_Position"},
                {ShaderDataType::Float3, "a_Normal"},
                {ShaderDataType::Float2, "a_UV"},
                {ShaderDataType::Float4, "a_Tangent"}
            };
        }
    };

    struct Submesh {
        uint32_t index_count{0};
        uint32_t first_index{0};
        int32_t vertex_offset{0};
        uint32_t material_index{0};
        AABB bounds;
    };

    class Mesh {
    public:
        Mesh(std::span<const Vertex> vertices,
             std::span<const uint32_t> indices,
             std::vector<Submesh> submeshes  = {},
             std::vector<Material> materials = {});

        Mesh(const Mesh&)                = delete;
        Mesh& operator=(const Mesh&)     = delete;
        Mesh(Mesh&&) noexcept            = default;
        Mesh& operator=(Mesh&&) noexcept = default;

        [[nodiscard]] static std::shared_ptr<Mesh> load(const std::filesystem::path& filepath);

        [[nodiscard]] static std::shared_ptr<Mesh> create_cube();
        [[nodiscard]] static std::shared_ptr<Mesh> create_plane();
        [[nodiscard]] static std::shared_ptr<Mesh> create_circle(uint32_t segments = 32);
        [[nodiscard]] static std::shared_ptr<Mesh> create_sphere(uint32_t latitude_segments = 32, uint32_t longitude_segments = 32);
        [[nodiscard]] static std::shared_ptr<Mesh> create_cylinder(uint32_t segments = 32);
        [[nodiscard]] static std::shared_ptr<Mesh> create_pyramid();

        [[nodiscard]] const Buffer& vertex_buffer() const noexcept { return vertex_buffer_; }
        [[nodiscard]] const Buffer& index_buffer() const noexcept { return index_buffer_; }
        [[nodiscard]] uint32_t vertex_count() const noexcept { return vertex_count_; }
        [[nodiscard]] uint32_t index_count() const noexcept { return index_count_; }

        [[nodiscard]] const std::vector<Submesh>& submeshes() const noexcept { return submeshes_; }
        [[nodiscard]] const AABB& bounds() const noexcept { return bounds_; }
        [[nodiscard]] const std::vector<Material>& materials() const noexcept { return materials_; }

    private:
        Buffer vertex_buffer_;
        Buffer index_buffer_;
        uint32_t vertex_count_{0};
        uint32_t index_count_{0};
        std::vector<Submesh> submeshes_;
        std::vector<Material> materials_;
        AABB bounds_{};
    };
}