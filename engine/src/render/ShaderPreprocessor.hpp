//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "render/Shader.hpp"

namespace engine {
    enum class ShaderStage : uint8_t {
        Vertex,
        Fragment,
        Geometry,
        Compute
    };

    struct PreprocessedShader {
        std::unordered_map<ShaderStage, std::string> stages;
        std::vector<std::filesystem::path> included_files; // Index matches GLSL #line source ID
    };

    class ShaderPreprocessor {
    public:
        [[nodiscard]] static std::expected<PreprocessedShader, std::string> preprocess_file(
            const std::filesystem::path& filepath,
            std::span<const std::filesystem::path> include_roots = {},
            std::span<const ShaderDefine> defines                = {}
        );

        [[nodiscard]] static std::expected<PreprocessedShader, std::string> preprocess_source(
            std::string_view source,
            const std::filesystem::path& virtual_path            = {},
            std::span<const std::filesystem::path> include_roots = {},
            std::span<const ShaderDefine> defines                = {}
        );
    };
}
