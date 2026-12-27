//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Shader.hpp"

namespace engine {
    class ShaderLibrary {
    public:
        struct StringHash {
            using is_transparent = void;

            size_t operator()(const std::string_view sv) const noexcept {
                return std::hash<std::string_view>{}(sv);
            }
        };

        using ShaderMap    = std::unordered_map<std::string, std::shared_ptr<Shader>, StringHash, std::equal_to<> >;
        using PathResolver = std::function<std::filesystem::path(std::string_view)>;

        explicit ShaderLibrary(std::filesystem::path include_root = {});
        ~ShaderLibrary() = default;

        ShaderLibrary(const ShaderLibrary&)            = delete;
        ShaderLibrary& operator=(const ShaderLibrary&) = delete;

        void set_path_resolver(PathResolver resolver);

        void add_include_root(std::filesystem::path include_root);
        void clear_include_roots();
        [[nodiscard]] const std::vector<std::filesystem::path>& include_roots() const { return include_roots_; }

        void add(std::string_view name, const std::shared_ptr<Shader>& shader);
        void add(const std::shared_ptr<Shader>& shader);
        void remove(std::string_view name);

        std::shared_ptr<Shader> load(std::string_view name,
                                     const std::filesystem::path& filepath,
                                     std::vector<ShaderDefine> defines = {});
        std::shared_ptr<Shader> load(const std::filesystem::path& filepath);

        bool reload(std::string_view name);
        void reload_all();
        uint32_t reload_modified();

        void clear();
        void clear_unused();

        [[nodiscard]] std::shared_ptr<Shader> get(std::string_view name) const;
        [[nodiscard]] bool exists(std::string_view name) const;
        [[nodiscard]] const ShaderMap& shaders() const { return shaders_; }

    private:
        [[nodiscard]] std::filesystem::path resolve_path(const std::filesystem::path& filepath) const;

        PathResolver path_resolver_;
        std::vector<std::filesystem::path> include_roots_;
        ShaderMap shaders_;
    };
}
