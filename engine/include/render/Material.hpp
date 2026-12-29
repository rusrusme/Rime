//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <glm/glm.hpp>

#include "asset/Asset.hpp"
#include "render/ShaderData.hpp"
#include "render/Texture.hpp"

namespace engine {
    class Shader;

    enum class AlphaMode : uint8_t {
        Opaque = 0,
        Mask,
        Blend
    };

    struct Material {
        std::string name;

        std::shared_ptr<Texture2D> albedo_map;
        std::shared_ptr<Texture2D> normal_map;
        std::shared_ptr<Texture2D> metallic_roughness_map;
        std::shared_ptr<Texture2D> ao_map;
        std::shared_ptr<Texture2D> emissive_map;

        glm::vec4 base_color_factor{1.0f};
        glm::vec3 emissive_factor{0.0f};
        float metallic_factor{1.0f};
        float roughness_factor{1.0f};
        float normal_scale{1.0f};
        float ao_strength{1.0f};
        float alpha_cutoff{0.5f};

        AlphaMode alpha_mode{AlphaMode::Opaque};
        bool double_sided{false};

        // Source handles for serialization
        AssetHandle albedo_handle{0};
        AssetHandle normal_handle{0};
        AssetHandle metallic_roughness_handle{0};
        AssetHandle ao_handle{0};
        AssetHandle emissive_handle{0};

        // Optional custom forward shader (nullptr = default engine mesh shader)
        std::shared_ptr<Shader> shader;
        // Optional callback invoked once per material bind (for custom uniforms / slots >= CUSTOM_TEXTURE_SLOT_START)
        std::function<void(const Shader&)> on_bind;

        [[nodiscard]] MaterialUniformData to_uniform_data() const noexcept {
            return MaterialUniformData{
                .base_color_factor = base_color_factor,
                .emissive_factor   = glm::vec4(emissive_factor, 0.0f),
                .metallic_factor   = metallic_factor,
                .roughness_factor  = roughness_factor,
                .normal_scale      = normal_map ? normal_scale : 0.0f,
                .ao_strength       = ao_map ? ao_strength : 0.0f,
                .alpha_cutoff      = (alpha_mode == AlphaMode::Mask) ? alpha_cutoff : -1.0f,
            };
        }
    };
}
