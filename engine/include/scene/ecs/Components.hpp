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
#include "render/RenderTypes.hpp"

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
        AssetHandle handle{0};

        MaterialComponent() = default;
        MaterialComponent(const AssetHandle h) : handle(h) {}
    };

    struct OrbitComponent {
        glm::vec3 center{0.0f, 0.85f, 0.0f};
        float radius{3.8f};
        float speed{0.75f};
        float phase{0.0f};

        float bob_amplitude{0.45f};
        float bob_speed{1.6f};
        float bob_phase{0.0f};

        float elapsed{0.0f};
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
        bool cast_shadows{true};

        DirectionalLightComponent() = default;

        DirectionalLightComponent(const glm::vec3& color, const float intensity = 1.0f, const bool cast_shadows = true)
            : color(color), intensity(intensity), cast_shadows(cast_shadows) {}
    };

    struct PointLightComponent {
        glm::vec3 color{1.0f, 1.0f, 1.0f};
        float intensity{1.0f};
        float radius{10.0f};
        bool cast_shadows{false};

        PointLightComponent() = default;

        PointLightComponent(const glm::vec3& color,
                            const float intensity = 1.0f,
                            const float radius = 10.0f,
                            const bool cast_shadows = false)
            : color(color), intensity(intensity), radius(radius), cast_shadows(cast_shadows) {}
    };

    struct SkyComponent {
        SkyMode mode{SkyMode::Procedural};
        AssetHandle hdri_handle{0}; // Optional equirectangular Texture2D asset (used when mode == SkyMode::Cubemap)
        uint32_t cubemap_resolution{1024};

        glm::vec3 zenith_color{0.08f, 0.24f, 0.62f};
        glm::vec3 horizon_color{0.48f, 0.66f, 0.88f};
        glm::vec3 ground_color{0.14f, 0.12f, 0.10f};
        float horizon_falloff{0.65f};
        float intensity{1.0f};
        float ibl_intensity{0.8f};
        float sun_disk_size{0.8f};       // Angular radius in degrees
        float sun_disk_intensity{32.0f}; // Linear HDR intensity (blooms naturally)

        FogMode fog_mode{FogMode::None};
        glm::vec3 fog_color{0.48f, 0.66f, 0.88f};
        float fog_density{0.0006f};
        float fog_start{200.0f};
        float fog_end{1800.0f};
        bool fog_match_sky{true};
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

        float volume = 1.0f;
        float pitch = 1.0f;
        bool loop = false;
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
