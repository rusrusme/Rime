//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <utility>
#include <vector>

#include "asset/Asset.hpp"
#include "asset/UUID.hpp"

namespace engine {
    // Data
    struct LabelComponent {
        std::string tag;

        LabelComponent() = default;

        LabelComponent(std::string t) : tag(std::move(t)) {}
    };

    struct IDComponent {
        UUID id;

        IDComponent() = default;

        IDComponent(const UUID& uuid) : id(uuid) {}
    };

    // Rendering
    struct TransformComponent {
        glm::vec3 position{0.0f, 0.0f, 0.0f};
        glm::vec3 rotation{0.0f, 0.0f, 0.0f}; // Euler-Winkel in Grad
        glm::vec3 scale{1.0f, 1.0f, 1.0f};

        TransformComponent() = default;

        TransformComponent(const glm::vec3& pos, const glm::vec3& rot = glm::vec3(0.0f), const glm::vec3& scl = glm::vec3(1.0f));

        [[nodiscard]] glm::quat get_orientation() const;
        [[nodiscard]] glm::mat4 get_matrix() const;
        [[nodiscard]] glm::vec3 get_forward() const;
        [[nodiscard]] glm::vec3 get_up() const;
        [[nodiscard]] glm::vec3 get_right() const;

        void set_dirty() const;

    private:
        mutable glm::mat4 cached_matrix_{1.0f};
        mutable glm::vec3 last_position_{0.0f, 0.0f, 0.0f};
        mutable glm::vec3 last_rotation_{0.0f, 0.0f, 0.0f};
        mutable glm::vec3 last_scale_{1.0f, 1.0f, 1.0f};
        mutable bool is_dirty_{true};
    };

    struct DisabledComponent {
        /* Empty */
    };

    struct MeshComponent {
        AssetHandle handle{0};

        MeshComponent() = default;

        MeshComponent(const AssetHandle h) : handle(h) {}
    };

    struct MaterialComponent {
        glm::vec4 color{1.0f};
        AssetHandle texture_handle{0};
        AssetHandle normal_texture_handle{0};
        AssetHandle metallic_roughness_texture_handle{0};

        float roughness{0.5f};
        float metallic{0.0f};

        MaterialComponent() = default;

        MaterialComponent(
            const glm::vec4 color,
            const AssetHandle texture = {0},
            const AssetHandle normal  = {0},
            const AssetHandle pbr     = {0}
        ) : color(color), texture_handle(texture), normal_texture_handle(normal), metallic_roughness_texture_handle(pbr) {}
    };

    struct CameraComponent {
        float fov{45.0f};
        float near_clip{0.1f};
        float far_clip{1000.0f};
        float aspect_ratio{16.0f / 9.0f};
        bool is_primary = true;

        CameraComponent() = default;

        CameraComponent(float fov, float near_clip = 0.1f, float far_clip = 1000.0f, bool is_primary = true);

        [[nodiscard]] const glm::mat4& view() const noexcept { return view_; }
        [[nodiscard]] const glm::mat4& projection() const noexcept { return projection_; }
        [[nodiscard]] const glm::mat4& view_projection() const noexcept { return view_projection_; }

        void set_viewport_size(uint32_t width, uint32_t height);
        void set_aspect_ratio(float aspect);
        void set_fov(float fov_degrees);
        void set_near_clip(float near_clip);
        void set_far_clip(float far_clip);

        void update_matrices(const TransformComponent& transform);

    private:
        glm::mat4 view_{1.0f};
        glm::mat4 projection_{1.0f};
        glm::mat4 view_projection_{1.0f};
    };

    struct FlyCameraControllerComponent {
        float move_speed{6.0f};
        float sprint_multiplier{2.0f};
        float mouse_sensitivity{0.12f};

        // false = mouse always moves camera
        // true  = mouse moves camera with RMB
        bool require_mouse_button{true};

        glm::vec2 last_mouse_position{0.0f};
        bool is_first_frame{true};
    };

    struct LODLevel {
        UUID mesh_handle;
        float max_distance{};
    };

    struct LODComponent {
        std::vector<LODLevel> levels;
        float max_draw_distance = 500.0f;
    };

    // Lighting
    struct DirectionalLightComponent {
        glm::vec3 color{1.0f, 1.0f, 1.0f};
        float intensity{1.0f};

        DirectionalLightComponent() = default;

        DirectionalLightComponent(const glm::vec3& color, float intensity = 1.0f) : color(color), intensity(intensity) {}
    };

    struct PointLightComponent {
        glm::vec3 color{1.0f, 1.0f, 1.0f};
        float intensity{1.0f};
        float radius{10.0f};

        PointLightComponent() = default;

        PointLightComponent(const glm::vec3& color, const float intensity = 1.0f, const float radius = 10.0f)
            : color(color), intensity(intensity), radius(radius) {}
    };

    // Physics
    enum class BodyType {
        STATIC,
        KINEMATIC,
        DYNAMIC
    };

    struct RigidBodyComponent {
        BodyType type = BodyType::STATIC;
        glm::vec3 velocity{0.0f};
    };

    // Audio
    enum class AudioTriggerCondition : uint8_t {
        PlayOnAwake,
        OnCollisionEnter,
        OnTriggerEnter,
        Manual
    };

    struct AudioSourceComponent {
        AssetHandle sound_handle{0};
        std::string filepath{};

        float volume    = 1.0f;
        float pitch     = 1.0f;
        bool loop       = false;
        bool is_spatial = true; // true = 3D Spatial Audio, false = 2D

        float min_distance = 1.0f;
        float max_distance = 100.0f;

        AudioTriggerCondition trigger_condition = AudioTriggerCondition::PlayOnAwake;

        // Runtime state
        bool is_playing = false;

        // Runtime handle managed by AudioLayer
        void* runtime_sound_ptr = nullptr;

        AudioSourceComponent() = default;

        explicit AudioSourceComponent(const AssetHandle handle) : sound_handle(handle) {}
    };

    struct AudioListenerComponent {
        bool is_primary = true;

        AudioListenerComponent() = default;
    };
}
