//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <memory>
#include <string>
#include <glm/glm.hpp>

namespace engine {
    class Texture2D;

    struct Material {
        std::string name;

        std::shared_ptr<Texture2D> albedo_map;
        std::shared_ptr<Texture2D> normal_map;
        std::shared_ptr<Texture2D> metallic_roughness_map;

        glm::vec4 base_color_factor{1.0f};
        float metallic_factor{1.0f};
        float roughness_factor{1.0f};

        bool double_sided{false};
    };
}
