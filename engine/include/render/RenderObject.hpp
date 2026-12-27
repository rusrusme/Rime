//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <glm/glm.hpp>

namespace engine {
    class Mesh;
    struct Material;

    struct RenderObject {
        const Mesh* mesh{nullptr};
        glm::mat4 transform{1.0f};
        const Material* material_override{nullptr}; // nullptr -> use mesh's own submesh materials
    };
}