//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <nlohmann/json.hpp>

#include "scene/Scene.hpp"

namespace engine {
    using json = nlohmann::json;

    struct SystemContext;

    class SceneSerializer {
    public:
        // Disk file
        static static void serialize(const std::string& filepath, SystemContext& context);
        static bool deserialize(const std::string& filepath, SystemContext& context);

        // In-memory Entity serialization API
        static json serialize_entity(Entity entity, SystemContext& context);
        static Entity deserialize_entity(const json& entity_json, SystemContext& context);

        // Math serialization helpers
        static json serialize_vec3(const glm::vec3& v);
        static json serialize_vec4(const glm::vec4& v);

        static glm::vec3 deserialize_vec3(const json& j);

        static glm::vec4 deserialize_vec4(const json& j);
    };
}
