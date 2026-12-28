//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <filesystem>
#include <memory>

#include "render/Material.hpp"

namespace engine {
    class AssetManager;

    class MaterialSerializer {
    public:
        static bool save(const std::filesystem::path& filepath, const Material& mat, const AssetManager& assets);
        static std::shared_ptr<Material> load(const std::filesystem::path& filepath, AssetManager& assets);
    };
}