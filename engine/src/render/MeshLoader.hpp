//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <filesystem>
#include <memory>

namespace engine {
    class Mesh;

    class MeshLoader {
    public:
        [[nodiscard]] static std::shared_ptr<Mesh> load(const std::filesystem::path& filepath);

    private:
        [[nodiscard]] static std::shared_ptr<Mesh> load_gltf(const std::filesystem::path& filepath);
    };
}