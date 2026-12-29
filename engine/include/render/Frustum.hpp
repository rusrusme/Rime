//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <array>
#include <glm/glm.hpp>

#include "math/AABB.hpp"

namespace engine {
    struct Frustum {
        // Plane equation: dot(plane.xyz, p) + plane.w >= 0 is inside
        // Order: Left, Right, Bottom, Top, Near, Far
        std::array<glm::vec4, 6> planes{};

        [[nodiscard]] static Frustum from_view_projection(const glm::mat4& vp) noexcept {
            const glm::vec4 row0{vp[0][0], vp[1][0], vp[2][0], vp[3][0]};
            const glm::vec4 row1{vp[0][1], vp[1][1], vp[2][1], vp[3][1]};
            const glm::vec4 row2{vp[0][2], vp[1][2], vp[2][2], vp[3][2]};
            const glm::vec4 row3{vp[0][3], vp[1][3], vp[2][3], vp[3][3]};

            Frustum f{};
            f.planes[0] = normalize_plane(row3 + row0); // Left
            f.planes[1] = normalize_plane(row3 - row0); // Right
            f.planes[2] = normalize_plane(row3 + row1); // Bottom
            f.planes[3] = normalize_plane(row3 - row1); // Top
            f.planes[4] = normalize_plane(row3 + row2); // Near
            f.planes[5] = normalize_plane(row3 - row2); // Far
            return f;
        }

        [[nodiscard]] bool intersects_aabb(const AABB& world_bounds) const noexcept {
            for (const glm::vec4& plane : planes) {
                const glm::vec3 p_vertex{
                    plane.x >= 0.0f ? world_bounds.max.x : world_bounds.min.x,
                    plane.y >= 0.0f ? world_bounds.max.y : world_bounds.min.y,
                    plane.z >= 0.0f ? world_bounds.max.z : world_bounds.min.z
                };
                if (glm::dot(glm::vec3(plane), p_vertex) + plane.w < 0.0f) {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] static AABB transform_aabb(const AABB& local_bounds, const glm::mat4& model) noexcept {
            const glm::vec3 center = (local_bounds.min + local_bounds.max) * 0.5f;
            const glm::vec3 extents = (local_bounds.max - local_bounds.min) * 0.5f;

            const glm::vec3 world_center = glm::vec3(model * glm::vec4(center, 1.0f));
            const glm::vec3 world_extents =
                    glm::abs(glm::vec3(model[0])) * extents.x +
                    glm::abs(glm::vec3(model[1])) * extents.y +
                    glm::abs(glm::vec3(model[2])) * extents.z;

            return AABB{
                .min = world_center - world_extents,
                .max = world_center + world_extents
            };
        }

    private:
        [[nodiscard]] static glm::vec4 normalize_plane(const glm::vec4& plane) noexcept {
            const float len = glm::length(glm::vec3(plane));
            return len > 1e-6f ? (plane / len) : plane;
        }
    };
}