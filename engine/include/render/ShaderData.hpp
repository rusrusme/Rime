//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace engine {
    constexpr uint32_t CAMERA_UBO_BINDING = 0;
    constexpr uint32_t FRAME_UBO_BINDING = 1;
    constexpr uint32_t MATERIAL_UBO_BINDING = 2;
    constexpr uint32_t LIGHT_UBO_BINDING = 3;
    constexpr uint32_t SHADOW_UBO_BINDING = 4;
    constexpr uint32_t ENVIRONMENT_UBO_BINDING = 5;
    constexpr uint32_t POINT_SHADOW_UBO_BINDING = 7;

    constexpr uint32_t MATERIAL_SLOT_ALBEDO = 0;
    constexpr uint32_t MATERIAL_SLOT_NORMAL = 1;
    constexpr uint32_t MATERIAL_SLOT_METALLIC_ROUGHNESS = 2;
    constexpr uint32_t MATERIAL_SLOT_AO = 3;
    constexpr uint32_t MATERIAL_SLOT_EMISSIVE = 4;
    constexpr uint32_t SHADOW_MAP_SLOT = 5;
    constexpr uint32_t SKY_CUBEMAP_SLOT = 6;
    constexpr uint32_t POINT_SHADOW_MAP_SLOT = 7;
    constexpr uint32_t CUSTOM_TEXTURE_SLOT_START = 8;

    constexpr uint32_t MAX_POINT_LIGHTS = 16;
    constexpr uint32_t MAX_SHADOW_POINT_LIGHTS = 8;
    constexpr uint32_t SHADOW_CASCADE_COUNT = 4;

    struct alignas(16) CameraUniformData {
        glm::mat4 view{1.0f};
        glm::mat4 projection{1.0f};
        glm::mat4 view_projection{1.0f};
        glm::vec4 position{0.0f, 0.0f, 0.0f, 1.0f};
    };

    struct alignas(16) FrameUniformData {
        glm::vec2 viewport_size{0.0f, 0.0f};
        float time{0.0f};
        float delta_time{0.0f};
    };

    struct alignas(16) MaterialUniformData {
        glm::vec4 base_color_factor{1.0f}; // offset 0
        glm::vec4 emissive_factor{0.0f};   // offset 16 (rgb = emissive, a = unused)
        float metallic_factor{1.0f};       // offset 32
        float roughness_factor{1.0f};      // offset 36
        float normal_scale{1.0f};          // offset 40 (0.0 when no normal map -> exact geometric normal)
        float ao_strength{1.0f};           // offset 44 (0.0 when no AO map -> exact 1.0)
        float alpha_cutoff{-1.0f};         // offset 48 (< 0.0 disables alpha discard)
        float _pad0{0.0f};                 // offset 52
        float _pad1{0.0f};                 // offset 56
        float _pad2{0.0f};                 // offset 60
    };

    static_assert(sizeof(MaterialUniformData) == 64, "MaterialUniformData must match std140 64-byte layout");

    struct alignas(16) DirectionalLightGPU {
        glm::vec4 direction_intensity{0.4f, 0.8f, 0.6f, 2.5f}; // xyz = dir toward light, w = intensity
        glm::vec4 color_pad{1.0f, 1.0f, 1.0f, 0.0f};           // rgb = linear color
    };

    static_assert(sizeof(DirectionalLightGPU) == 32, "DirectionalLightGPU must match std140 32-byte layout");

    struct alignas(16) PointLightGPU {
        glm::vec4 position_radius{0.0f, 0.0f, 0.0f, 10.0f}; // xyz = world position, w = radius
        glm::vec4 color_intensity{1.0f, 1.0f, 1.0f, 1.0f};  // rgb = linear color, w = intensity
    };

    static_assert(sizeof(PointLightGPU) == 32, "PointLightGPU must match std140 32-byte layout");

    struct alignas(16) LightUniformData {
        DirectionalLightGPU directional{};
        glm::vec4 ambient_color_intensity{1.0f, 1.0f, 1.0f, 0.12f}; // rgb = color, w = intensity
        uint32_t point_light_count{0};
        uint32_t _pad0{0};
        uint32_t _pad1{0};
        uint32_t _pad2{0};
        PointLightGPU point_lights[MAX_POINT_LIGHTS]{};
    };

    static_assert(sizeof(LightUniformData) == 576, "LightUniformData must match std140 576-byte layout");

    struct alignas(16) ShadowUniformData {
        glm::mat4 light_space_matrices[SHADOW_CASCADE_COUNT]{}; // offset 0   (256 bytes)
        glm::vec4 cascade_splits{0.0f};                         // offset 256 (view-space far depth per cascade)
        glm::vec4 cascade_texel_sizes{0.0f};                    // offset 272 (world meters per shadow texel)
        glm::vec4 shadow_params{0.0005f, 1.5f, 0.0f, 0.0f};     // offset 288 (x=depth_bias, y=normal_bias, z=enabled, w=debug)
    };

    static_assert(sizeof(ShadowUniformData) == 304, "ShadowUniformData must match std140 304-byte layout");

    struct alignas(16) EnvironmentUniformData {
        glm::vec4 sky_zenith_intensity{0.08f, 0.24f, 0.62f, 1.0f}; // offset 0:  rgb = linear zenith, w = sky_intensity
        glm::vec4 sky_horizon_falloff{0.48f, 0.66f, 0.88f, 0.65f}; // offset 16: rgb = linear horizon, w = horizon_falloff
        glm::vec4 sky_ground_max_lod{0.14f, 0.12f, 0.10f, 0.0f};   // offset 32: rgb = linear ground bounce, w = cubemap max_lod
        glm::vec4 sky_params{0.0f, 0.9999f, 32.0f, 0.8f};          // offset 48: x = SkyMode, y = sun_disk_cos, z = sun_disk_intensity, w = ibl_intensity
        glm::vec4 fog_color_density{0.48f, 0.66f, 0.88f, 0.0f};    // offset 64: rgb = linear fog color, w = fog_density
        glm::vec4 fog_params{0.0f, 100.0f, 1500.0f, 1.0f};         // offset 80: x = FogMode, y = fog_start, z = fog_end, w = fog_match_sky (0/1)
    };

    static_assert(sizeof(EnvironmentUniformData) == 96, "EnvironmentUniformData must match std140 96-byte layout");

    struct alignas(16) PointShadowUniformData {
        // Indexed by point light index [0..MAX_POINT_LIGHTS-1]:
        // x = cubemap array layer index (< 0.0 means unshadowed), y = near_plane, z = far_plane (radius), w = unused
        glm::vec4 light_shadow_info[MAX_POINT_LIGHTS]{}; // offset 0   (256 bytes)
        // x = depth_bias (world meters), y = normal_bias (texels), z = enabled (0/1), w = pcf_radius (texels)
        glm::vec4 params{0.015f, 1.5f, 0.0f, 1.5f};      // offset 256 (16 bytes)
    };

    static_assert(sizeof(PointShadowUniformData) == 272, "PointShadowUniformData must match std140 272-byte layout");
}
