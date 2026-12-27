//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace engine {
    constexpr uint32_t CAMERA_UBO_BINDING   = 0;
    constexpr uint32_t FRAME_UBO_BINDING    = 1;
    constexpr uint32_t MATERIAL_UBO_BINDING = 2;

    constexpr uint32_t MATERIAL_SLOT_ALBEDO             = 0;
    constexpr uint32_t MATERIAL_SLOT_NORMAL             = 1;
    constexpr uint32_t MATERIAL_SLOT_METALLIC_ROUGHNESS = 2;
    constexpr uint32_t MATERIAL_SLOT_AO                 = 3;
    constexpr uint32_t MATERIAL_SLOT_EMISSIVE           = 4;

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
}
