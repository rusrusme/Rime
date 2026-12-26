//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <glm/glm.hpp>

namespace engine {
    class Mesh;
    class Texture2D;

    struct RenderObject {
        const Mesh* mesh{nullptr};
        glm::mat4 transform{1.0f};

        bool use_material_override{false};
        glm::vec4 albedo_color{1.0f};
        const Texture2D* albedo_texture{nullptr};
        const Texture2D* normal_texture{nullptr};
        const Texture2D* metallic_roughness_texture{nullptr};
        float metallic{0.0f};
        float roughness{1.0f};
    };
}
