//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <limits>
#include <glm/glm.hpp>

namespace engine {
    struct AABB {
        glm::vec3 min{std::numeric_limits<float>::max()};
        glm::vec3 max{std::numeric_limits<float>::lowest()};

        [[nodiscard]] bool valid() const noexcept {
            return min.x <= max.x && min.y <= max.y && min.z <= max.z;
        }

        [[nodiscard]] glm::vec3 center() const noexcept {
            return (min + max) * 0.5f;
        }

        [[nodiscard]] glm::vec3 extents() const noexcept {
            return (max - min) * 0.5f;
        }

        [[nodiscard]] glm::vec3 size() const noexcept {
            return max - min;
        }

        void expand(const glm::vec3& point) noexcept {
            min = glm::min(min, point);
            max = glm::max(max, point);
        }

        void expand(const AABB& other) noexcept {
            if (!other.valid()) return;
            min = glm::min(min, other.min);
            max = glm::max(max, other.max);
        }

        // Fast exact world-space AABB from a local AABB + model matrix
        [[nodiscard]] AABB transformed(const glm::mat4& transform) const noexcept {
            if (!valid()) return {};

            glm::vec3 new_min(transform[3]);
            glm::vec3 new_max(transform[3]);

            for (int i = 0; i < 3; ++i) {
                const glm::vec3 axis(transform[i]);
                const glm::vec3 a = axis * min[i];
                const glm::vec3 b = axis * max[i];
                new_min           += glm::min(a, b);
                new_max           += glm::max(a, b);
            }

            return {.min = new_min, .max = new_max};
        }
    };
}