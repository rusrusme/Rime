//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <glm/glm.hpp>

#include "asset/AssetManager.hpp"
#include "math/Ray.hpp"
#include "render/Mesh.hpp"
#include "scene/Scene.hpp"
#include "scene/ecs/Components.hpp"
#include "scene/ecs/Entity.hpp"

namespace engine {
    struct MeshRaycastHit {
        RayHit hit{};
        uint32_t submesh_index{0};

        [[nodiscard]] explicit operator bool() const noexcept { return hit.hit; }
    };

    struct SceneRaycastHit {
        RayHit hit{};
        entt::entity entity{entt::null};
        uint32_t submesh_index{0};

        [[nodiscard]] explicit operator bool() const noexcept { return hit.hit && entity != entt::null; }
        [[nodiscard]] Entity to_entity(Scene& scene) const noexcept { return Entity{entity, &scene}; }
    };

    namespace raycast {
        // Tests a world-space ray against a Mesh's oriented local bounds and submesh bounds
        [[nodiscard]] inline MeshRaycastHit intersect_mesh_bounds(
            const Ray& world_ray,
            const Mesh& mesh,
            const glm::mat4& model,
            const float max_distance = DEFAULT_MAX_DISTANCE) noexcept {
            if (max_distance < 0.0f || std::abs(glm::determinant(model)) < 1e-8f) {
                return {};
            }

            const glm::mat4 inv_model = glm::inverse(model);
            const glm::vec3 local_origin = glm::vec3(inv_model * glm::vec4(world_ray.origin, 1.0f));
            const glm::vec3 local_dir_raw = glm::vec3(inv_model * glm::vec4(world_ray.direction, 0.0f));
            const float local_dir_len = glm::length(local_dir_raw);
            if (local_dir_len <= 1e-7f) {
                return {};
            }

            const Ray local_ray{
                .origin    = local_origin,
                .direction = local_dir_raw / local_dir_len
            };
            const float local_max_dist = max_distance * local_dir_len;

            // Broadphase against whole-mesh local AABB
            if (!intersect_aabb(local_ray, mesh.bounds(), local_max_dist)) {
                return {};
            }

            const glm::mat3 normal_matrix = glm::mat3(glm::transpose(inv_model));
            const auto& submeshes = mesh.submeshes();

            MeshRaycastHit closest{};
            closest.hit.distance = max_distance;

            if (submeshes.empty()) {
                if (const RayHit local_hit = intersect_aabb(local_ray, mesh.bounds(), local_max_dist)) {
                    const float world_dist = local_hit.distance / local_dir_len;
                    if (world_dist <= closest.hit.distance) {
                        closest.hit = RayHit{
                            .hit      = true,
                            .distance = world_dist,
                            .point    = world_ray.at(world_dist),
                            .normal   = glm::normalize(normal_matrix * local_hit.normal)
                        };
                        closest.submesh_index = 0;
                    }
                }
                return closest;
            }

            for (uint32_t i = 0; i < static_cast<uint32_t>(submeshes.size()); ++i) {
                const Submesh& submesh = submeshes[i];
                if (submesh.index_count == 0) {
                    continue;
                }

                const bool has_sub_bounds = (submesh.bounds.min != submesh.bounds.max);
                const AABB& local_bounds = has_sub_bounds ? submesh.bounds : mesh.bounds();

                if (const RayHit local_hit = intersect_aabb(local_ray, local_bounds, closest.hit.distance * local_dir_len)) {
                    const float world_dist = local_hit.distance / local_dir_len;
                    if (world_dist <= closest.hit.distance) {
                        closest.hit = RayHit{
                            .hit      = true,
                            .distance = world_dist,
                            .point    = world_ray.at(world_dist),
                            .normal   = glm::normalize(normal_matrix * local_hit.normal)
                        };
                        closest.submesh_index = i;
                    }
                }
            }

            return closest;
        }

        // Picks the closest active MeshComponent entity along a world-space ray
        [[nodiscard]] inline SceneRaycastHit raycast_scene(
            const Ray& world_ray,
            Scene& scene,
            AssetManager& assets,
            const float max_distance = DEFAULT_MAX_DISTANCE) {
            SceneRaycastHit closest{};
            closest.hit.distance = max_distance;

            auto mesh_view = scene.view<TransformComponent, MeshComponent>(exclude<DisabledComponent>);
            for (const auto& [entity_handle, transform, mesh_comp] : mesh_view.each()) {
                const auto mesh_asset = assets.get<Mesh>(mesh_comp.handle);
                if (!mesh_asset) {
                    continue;
                }

                if (const MeshRaycastHit mesh_hit = intersect_mesh_bounds(
                    world_ray, *mesh_asset, transform.get_matrix(), closest.hit.distance)) {
                    closest.hit = mesh_hit.hit;
                    closest.entity = entity_handle;
                    closest.submesh_index = mesh_hit.submesh_index;
                }
            }

            return closest;
        }
    }
}
