//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/Shader.hpp"

#include <utility>
#include <vector>
#include <glad/glad.h>
#include <glm/gtc/type_ptr.hpp>

#include "ShaderPreprocessor.hpp"
#include "core/Assertions.hpp"
#include "core/Log.hpp"

namespace engine {
    namespace {
        GLenum to_gl_stage(const ShaderStage stage) {
            switch (stage) {
                case ShaderStage::Vertex: return GL_VERTEX_SHADER;
                case ShaderStage::Fragment: return GL_FRAGMENT_SHADER;
                case ShaderStage::Geometry: return GL_GEOMETRY_SHADER;
                case ShaderStage::Compute: return GL_COMPUTE_SHADER;
            }
            CORE_ASSERT(false, "Unknown ShaderStage");
            return 0;
        }

        const char* stage_name(const ShaderStage stage) {
            switch (stage) {
                case ShaderStage::Vertex: return "Vertex";
                case ShaderStage::Fragment: return "Fragment";
                case ShaderStage::Geometry: return "Geometry";
                case ShaderStage::Compute: return "Compute";
            }
            return "Unknown";
        }

        void log_included_files(const std::vector<std::filesystem::path>& files) {
            if (files.size() <= 1) return;
            CORE_ERROR("  Shader file map:");
            for (size_t i = 0; i < files.size(); ++i) {
                CORE_ERROR("    [{}] {}", i, files[i].string());
            }
        }

        uint32_t compile_and_link(const std::string& name, const PreprocessedShader& preprocessed) {
            std::vector<GLuint> compiled_shaders;
            compiled_shaders.reserve(preprocessed.stages.size());

            auto cleanup_shaders = [&] {
                for (const GLuint shader : compiled_shaders) {
                    glDeleteShader(shader);
                }
                compiled_shaders.clear();
            };

            for (const auto& [stage, source] : preprocessed.stages) {
                const GLuint shader = glCreateShader(to_gl_stage(stage));
                const char* src_ptr = source.c_str();
                const auto src_len  = static_cast<GLint>(source.size());
                glShaderSource(shader, 1, &src_ptr, &src_len);
                glCompileShader(shader);

                GLint compiled = GL_FALSE;
                glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
                if (compiled == GL_FALSE) {
                    GLint log_len = 0;
                    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_len);
                    std::string info_log(static_cast<size_t>(std::max(log_len, 1)), '\0');
                    glGetShaderInfoLog(shader, log_len, nullptr, info_log.data());

                    CORE_ERROR("[Shader] {} compilation failed for '{}':\n{}", stage_name(stage), name, info_log);
                    log_included_files(preprocessed.included_files);

                    glDeleteShader(shader);
                    cleanup_shaders();
                    return 0;
                }

                compiled_shaders.push_back(shader);
            }

            const GLuint program = glCreateProgram();
            for (const GLuint shader : compiled_shaders) {
                glAttachShader(program, shader);
            }
            glLinkProgram(program);

            GLint linked = GL_FALSE;
            glGetProgramiv(program, GL_LINK_STATUS, &linked);

            for (const GLuint shader : compiled_shaders) {
                glDetachShader(program, shader);
                glDeleteShader(shader);
            }

            if (linked == GL_FALSE) {
                GLint log_len = 0;
                glGetProgramiv(program, GL_INFO_LOG_LENGTH, &log_len);
                std::string info_log(static_cast<size_t>(std::max(log_len, 1)), '\0');
                glGetProgramInfoLog(program, log_len, nullptr, info_log.data());

                CORE_ERROR("[Shader] Program link failed for '{}':\n{}", name, info_log);
                glDeleteProgram(program);
                return 0;
            }

            return program;
        }
    }

    Shader::Shader(std::filesystem::path filepath,
                   std::vector<std::filesystem::path> include_roots,
                   std::vector<ShaderDefine> defines)
        : name_(filepath.stem().string()),
          filepath_(std::move(filepath)),
          include_roots_(std::move(include_roots)),
          defines_(std::move(defines)) {
        reload();
    }

    Shader::Shader(std::string name,
                   const std::string_view source,
                   std::vector<std::filesystem::path> include_roots,
                   std::vector<ShaderDefine> defines)
        : name_(std::move(name)),
          include_roots_(std::move(include_roots)),
          defines_(std::move(defines)) {
        auto preprocessed = ShaderPreprocessor::preprocess_source(source, {}, include_roots_, defines_);
        if (!preprocessed) {
            CORE_ERROR("[Shader] Preprocessing failed for '{}': {}", name_, preprocessed.error());
            return;
        }
        renderer_id_ = compile_and_link(name_, *preprocessed);
        if (renderer_id_ != 0) {
            capture_dependencies(std::move(preprocessed->included_files));
        }
    }

    Shader::~Shader() {
        release();
    }

    Shader::Shader(Shader&& other) noexcept
        : renderer_id_(std::exchange(other.renderer_id_, 0)),
          name_(std::move(other.name_)),
          filepath_(std::move(other.filepath_)),
          include_roots_(std::move(other.include_roots_)),
          defines_(std::move(other.defines_)),
          dependencies_(std::move(other.dependencies_)),
          dependency_timestamps_(std::move(other.dependency_timestamps_)),
          uniform_cache_(std::move(other.uniform_cache_)) {}

    Shader& Shader::operator=(Shader&& other) noexcept {
        if (this != &other) {
            release();
            renderer_id_           = std::exchange(other.renderer_id_, 0);
            name_                  = std::move(other.name_);
            filepath_              = std::move(other.filepath_);
            include_roots_         = std::move(other.include_roots_);
            defines_               = std::move(other.defines_);
            dependencies_          = std::move(other.dependencies_);
            dependency_timestamps_ = std::move(other.dependency_timestamps_);
            uniform_cache_         = std::move(other.uniform_cache_);
        }
        return *this;
    }

    bool Shader::reload() {
        if (filepath_.empty()) {
            CORE_WARN("[Shader] Cannot reload in-memory shader '{}'", name_);
            refresh_dependency_timestamps();
            return false;
        }

        auto preprocessed = ShaderPreprocessor::preprocess_file(filepath_, include_roots_, defines_);
        if (!preprocessed) {
            CORE_ERROR("[Shader] Preprocessing failed for '{}': {}", name_, preprocessed.error());
            refresh_dependency_timestamps();
            return false;
        }

        const uint32_t new_program = compile_and_link(name_, *preprocessed);
        if (new_program == 0) {
            refresh_dependency_timestamps();
            return false;
        }

        release();
        renderer_id_ = new_program;
        capture_dependencies(std::move(preprocessed->included_files));
        return true;
    }

    bool Shader::needs_reload() const {
        if (filepath_.empty() || dependency_timestamps_.empty()) {
            return false;
        }

        std::error_code ec;
        for (const auto& [path, saved_time] : dependency_timestamps_) {
            const auto current_time = std::filesystem::last_write_time(path, ec);
            if (!ec && current_time != saved_time) {
                return true;
            }
        }
        return false;
    }

    void Shader::capture_dependencies(std::vector<std::filesystem::path> files) {
        dependencies_.clear();
        dependency_timestamps_.clear();

        std::error_code ec;
        for (auto& path : files) {
            if (path.empty() || path == "<memory>") continue;
            const auto mtime = std::filesystem::last_write_time(path, ec);
            if (!ec) {
                dependency_timestamps_.emplace_back(path, mtime);
            }
            dependencies_.push_back(std::move(path));
        }
    }

    bool Shader::reload(const std::span<const std::filesystem::path> include_roots) {
        include_roots_.assign(include_roots.begin(), include_roots.end());
        return reload();
    }

    void Shader::bind() const {
        CORE_ASSERT(renderer_id_ != 0, "Cannot bind an invalid shader");
        glUseProgram(renderer_id_);
    }

    void Shader::unbind() {
        glUseProgram(0);
    }

    int Shader::uniform_location(const std::string_view name) const {
        if (const auto it = uniform_cache_.find(name); it != uniform_cache_.end()) {
            return it->second;
        }
        std::string key(name);
        const int location = glGetUniformLocation(renderer_id_, key.c_str());
        uniform_cache_.emplace(std::move(key), location);
        return location;
    }

    void Shader::set_int(const std::string_view name, const int value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniform1i(renderer_id_, loc, value);
        }
    }

    void Shader::set_float(const std::string_view name, const float value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniform1f(renderer_id_, loc, value);
        }
    }

    void Shader::set_vec2(const std::string_view name, const glm::vec2& value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniform2fv(renderer_id_, loc, 1, glm::value_ptr(value));
        }
    }

    void Shader::set_vec3(const std::string_view name, const glm::vec3& value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniform3fv(renderer_id_, loc, 1, glm::value_ptr(value));
        }
    }

    void Shader::set_vec4(const std::string_view name, const glm::vec4& value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniform4fv(renderer_id_, loc, 1, glm::value_ptr(value));
        }
    }

    void Shader::set_mat3(const std::string_view name, const glm::mat3& value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniformMatrix3fv(renderer_id_, loc, 1, GL_FALSE, glm::value_ptr(value));
        }
    }

    void Shader::set_mat4(const std::string_view name, const glm::mat4& value) const {
        CORE_ASSERT(renderer_id_ != 0);
        if (const int loc = uniform_location(name); loc != -1) {
            glProgramUniformMatrix4fv(renderer_id_, loc, 1, GL_FALSE, glm::value_ptr(value));
        }
    }

    void Shader::release() {
        if (renderer_id_ != 0) {
            glDeleteProgram(renderer_id_);
            renderer_id_ = 0;
        }
        uniform_cache_.clear();
    }

    void Shader::refresh_dependency_timestamps() {
        std::error_code ec;
        for (auto& [path, saved_time] : dependency_timestamps_) {
            const auto current_time = std::filesystem::last_write_time(path, ec);
            if (!ec) {
                saved_time = current_time;
            }
        }
    }
}
