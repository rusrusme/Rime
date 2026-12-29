//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <glm/glm.hpp>

#include "math/AABB.hpp"

namespace engine {
    struct Ray {
        glm::vec3 origin{0.0f};
        glm::vec3 direction{0.0f, 0.0f, -1.0f}; // Expected to be normalized

        [[nodiscard]] static Ray from_origin_direction(const glm::vec3& origin, const glm::vec3& direction) noexcept {
            const float len = glm::length(direction);
            return Ray{
                .origin    = origin,
                .direction = len > 1e-7f ? (direction / len) : glm::vec3(0.0f, 0.0f, -1.0f)
            };
        }

        [[nodiscard]] glm::vec3 at(const float t) const noexcept {
            return origin + direction * t;
        }
    };

    struct RayHit {
        bool hit{false};
        float distance{std::numeric_limits<float>::max()};
        glm::vec3 point{0.0f};
        glm::vec3 normal{0.0f};

        [[nodiscard]] explicit operator bool() const noexcept { return hit; }
    };

    namespace raycast {
        inline constexpr float DEFAULT_MAX_DISTANCE = 1e6f;

        [[nodiscard]] inline RayHit intersect_plane(
            const Ray& ray,
            const glm::vec3& plane_point,
            const glm::vec3& plane_normal,
            const bool double_sided = true,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            const float n_len = glm::length(plane_normal);
            if (n_len <= 1e-7f || max_distance < 0.0f) {
                return {};
            }

            const glm::vec3 n = plane_normal / n_len;
            const float denom = glm::dot(ray.direction, n);

            if (double_sided) {
                if (std::abs(denom) < 1e-6f) {
                    return {};
                }
            }
            else if (denom >= -1e-6f) {
                return {};
            }

            const float t = glm::dot(plane_point - ray.origin, n) / denom;
            if (t < 0.0f || t > max_distance) {
                return {};
            }

            return RayHit{
                .hit      = true,
                .distance = t,
                .point    = ray.at(t),
                .normal   = (denom < 0.0f) ? n : -n
            };
        }

        // Returns clamped [out_t_min, out_t_max] intersection interval along ray (useful for terrain/volume raymarching)
        [[nodiscard]] inline bool intersect_aabb_interval(
            const Ray& ray,
            const AABB& box,
            float& out_t_min,
            float& out_t_max,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            if (max_distance < 0.0f) {
                return false;
            }

            float t_min = -std::numeric_limits<float>::infinity();
            float t_max = std::numeric_limits<float>::infinity();

            for (int axis = 0; axis < 3; ++axis) {
                const float origin = ray.origin[axis];
                const float dir = ray.direction[axis];

                if (std::abs(dir) < 1e-8f) {
                    if (origin < box.min[axis] || origin > box.max[axis]) {
                        return false;
                    }
                    continue;
                }

                const float inv_d = 1.0f / dir;
                float t1 = (box.min[axis] - origin) * inv_d;
                float t2 = (box.max[axis] - origin) * inv_d;
                if (t1 > t2) {
                    std::swap(t1, t2);
                }

                t_min = std::max(t_min, t1);
                t_max = std::min(t_max, t2);
                if (t_min > t_max) {
                    return false;
                }
            }

            if (t_max < 0.0f || t_min > max_distance) {
                return false;
            }

            out_t_min = std::max(t_min, 0.0f);
            out_t_max = std::min(t_max, max_distance);
            return out_t_min <= out_t_max;
        }

        [[nodiscard]] inline RayHit intersect_aabb(
            const Ray& ray,
            const AABB& box,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            if (max_distance < 0.0f) {
                return {};
            }

            float t_min = -std::numeric_limits<float>::infinity();
            float t_max = std::numeric_limits<float>::infinity();
            int hit_axis = -1;
            float hit_sign = 0.0f;

            for (int axis = 0; axis < 3; ++axis) {
                const float origin = ray.origin[axis];
                const float dir = ray.direction[axis];

                if (std::abs(dir) < 1e-8f) {
                    if (origin < box.min[axis] || origin > box.max[axis]) {
                        return {};
                    }
                    continue;
                }

                const float inv_d = 1.0f / dir;
                float t1 = (box.min[axis] - origin) * inv_d;
                float t2 = (box.max[axis] - origin) * inv_d;
                const float face_sign = (dir >= 0.0f) ? -1.0f : 1.0f;
                if (t1 > t2) {
                    std::swap(t1, t2);
                }

                if (t1 > t_min) {
                    t_min = t1;
                    hit_axis = axis;
                    hit_sign = face_sign;
                }

                t_max = std::min(t_max, t2);
                if (t_min > t_max) {
                    return {};
                }
            }

            if (t_max < 0.0f || t_min > max_distance) {
                return {};
            }

            // Ray starts inside the box
            if (t_min < 0.0f) {
                return RayHit{
                    .hit      = true,
                    .distance = 0.0f,
                    .point    = ray.origin,
                    .normal   = -ray.direction
                };
            }

            glm::vec3 normal{0.0f};
            if (hit_axis >= 0) {
                normal[hit_axis] = hit_sign;
            }

            return RayHit{
                .hit      = true,
                .distance = t_min,
                .point    = ray.at(t_min),
                .normal   = normal
            };
        }

        [[nodiscard]] inline RayHit intersect_sphere(
            const Ray& ray,
            const glm::vec3& center,
            const float radius,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            if (radius <= 0.0f || max_distance < 0.0f) {
                return {};
            }

            const glm::vec3 oc = ray.origin - center;
            const float b = glm::dot(oc, ray.direction);
            const float c = glm::dot(oc, oc) - radius * radius;
            const float disc = b * b - c;

            if (disc < 0.0f) {
                return {};
            }

            const float sqrt_disc = std::sqrt(disc);
            float t = -b - sqrt_disc;
            if (t < 0.0f) {
                t = -b + sqrt_disc;
            }
            if (t < 0.0f || t > max_distance) {
                return {};
            }

            const glm::vec3 point = ray.at(t);
            return RayHit{
                .hit      = true,
                .distance = t,
                .point    = point,
                .normal   = (point - center) / radius
            };
        }

        [[nodiscard]] inline RayHit intersect_triangle(
            const Ray& ray,
            const glm::vec3& v0,
            const glm::vec3& v1,
            const glm::vec3& v2,
            const bool cull_backface = true,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            if (max_distance < 0.0f) {
                return {};
            }

            constexpr float EPS = 1e-7f;
            const glm::vec3 e1 = v1 - v0;
            const glm::vec3 e2 = v2 - v0;
            const glm::vec3 p = glm::cross(ray.direction, e2);
            const float det = glm::dot(e1, p);

            if (cull_backface) {
                if (det < EPS) return {};
            }
            else if (std::abs(det) < EPS) {
                return {};
            }

            const float inv_det = 1.0f / det;
            const glm::vec3 t_vec = ray.origin - v0;
            const float u = glm::dot(t_vec, p) * inv_det;
            if (u < 0.0f || u > 1.0f) {
                return {};
            }

            const glm::vec3 q = glm::cross(t_vec, e1);
            const float v = glm::dot(ray.direction, q) * inv_det;
            if (v < 0.0f || (u + v) > 1.0f) {
                return {};
            }

            const float t = glm::dot(e2, q) * inv_det;
            if (t < 0.0f || t > max_distance) {
                return {};
            }

            glm::vec3 normal = glm::cross(e1, e2);
            const float len = glm::length(normal);
            normal = len > EPS ? (normal / len) : glm::vec3(0.0f, 1.0f, 0.0f);
            if (!cull_backface && det < 0.0f) {
                normal = -normal;
            }

            return RayHit{
                .hit      = true,
                .distance = t,
                .point    = ray.at(t),
                .normal   = normal
            };
        }

        // Exact triangle test against an indexed position buffer in local space
        [[nodiscard]] inline RayHit intersect_triangles(
            const Ray& local_ray,
            const std::span<const glm::vec3> positions,
            const std::span<const uint32_t> indices,
            const bool cull_backface = true,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            RayHit closest{};
            closest.distance = max_distance;

            const size_t tri_count = indices.size() / 3;
            for (size_t i = 0; i < tri_count; ++i) {
                const uint32_t i0 = indices[i * 3 + 0];
                const uint32_t i1 = indices[i * 3 + 1];
                const uint32_t i2 = indices[i * 3 + 2];
                if (i0 >= positions.size() || i1 >= positions.size() || i2 >= positions.size()) {
                    continue;
                }

                if (const RayHit hit = intersect_triangle(
                    local_ray, positions[i0], positions[i1], positions[i2], cull_backface, closest.distance)) {
                    closest = hit;
                }
            }

            return closest;
        }
    }
}
