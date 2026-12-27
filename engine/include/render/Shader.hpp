//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

namespace engine {
    struct ShaderDefine {
        std::string name;
        std::string value;
    };

    class Shader {
    public:
        Shader() = default;
        explicit Shader(std::filesystem::path filepath,
                        std::vector<std::filesystem::path> include_roots = {},
                        std::vector<ShaderDefine> defines                = {});
        Shader(std::string name,
               std::string_view source,
               std::vector<std::filesystem::path> include_roots = {},
               std::vector<ShaderDefine> defines                = {});
        ~Shader();

        Shader(const Shader&)            = delete;
        Shader& operator=(const Shader&) = delete;
        Shader(Shader&& other) noexcept;
        Shader& operator=(Shader&& other) noexcept;

        bool reload();
        bool reload(std::span<const std::filesystem::path> include_roots);
        [[nodiscard]] bool needs_reload() const;

        void bind() const;
        static void unbind();

        void set_int(std::string_view name, int value) const;
        void set_float(std::string_view name, float value) const;
        void set_vec2(std::string_view name, const glm::vec2& value) const;
        void set_vec3(std::string_view name, const glm::vec3& value) const;
        void set_vec4(std::string_view name, const glm::vec4& value) const;
        void set_mat3(std::string_view name, const glm::mat3& value) const;
        void set_mat4(std::string_view name, const glm::mat4& value) const;

        [[nodiscard]] const std::string& name() const noexcept { return name_; }
        [[nodiscard]] const std::filesystem::path& filepath() const noexcept { return filepath_; }
        [[nodiscard]] const std::vector<ShaderDefine>& defines() const noexcept { return defines_; }
        [[nodiscard]] const std::vector<std::filesystem::path>& dependencies() const noexcept { return dependencies_; }
        [[nodiscard]] uint32_t renderer_id() const noexcept { return renderer_id_; }
        [[nodiscard]] bool valid() const noexcept { return renderer_id_ != 0; }

    private:
        struct StringHash {
            using is_transparent = void;
            size_t operator()(const std::string_view sv) const noexcept { return std::hash<std::string_view>{}(sv); }
            size_t operator()(const std::string& s) const noexcept { return std::hash<std::string_view>{}(s); }
            size_t operator()(const char* s) const noexcept { return std::hash<std::string_view>{}(s); }
        };

        [[nodiscard]] int uniform_location(std::string_view name) const;
        void capture_dependencies(std::vector<std::filesystem::path> files);
        void release();
        void refresh_dependency_timestamps();

        uint32_t renderer_id_ = 0;
        std::string name_;
        std::filesystem::path filepath_;
        std::vector<std::filesystem::path> include_roots_;
        std::vector<ShaderDefine> defines_;
        std::vector<std::filesystem::path> dependencies_;
        std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type> > dependency_timestamps_;
        mutable std::unordered_map<std::string, int, StringHash, std::equal_to<> > uniform_cache_;
    };
}
