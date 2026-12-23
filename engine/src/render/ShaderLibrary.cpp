//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/ShaderLibrary.hpp"

#include <ranges>
#include <utility>

#include "core/Log.hpp"

namespace engine {
    ShaderLibrary::ShaderLibrary(std::filesystem::path include_root)
        : include_root_(std::move(include_root)) {}

    void ShaderLibrary::set_include_root(std::filesystem::path include_root) {
        include_root_ = std::move(include_root);
    }

    void ShaderLibrary::add(const std::string_view name, const std::shared_ptr<Shader>& shader) {
        if (!shader) {
            CORE_WARN("[ShaderLibrary] Attempted to register null shader '{}'", name);
            return;
        }
        if (shaders_.contains(name)) {
            CORE_WARN("[ShaderLibrary] Shader '{}' is already registered", name);
            return;
        }
        shaders_.emplace(std::string(name), shader);
    }

    void ShaderLibrary::add(const std::shared_ptr<Shader>& shader) {
        if (!shader) {
            CORE_WARN("[ShaderLibrary] Attempted to register null shader");
            return;
        }
        add(shader->name(), shader);
    }

    void ShaderLibrary::remove(const std::string_view name) {
        if (const auto it = shaders_.find(name); it != shaders_.end()) {
            shaders_.erase(it);
        }
        else {
            CORE_WARN("[ShaderLibrary] Shader '{}' not found for removal", name);
        }
    }

    std::shared_ptr<Shader> ShaderLibrary::load(const std::string_view name, const std::filesystem::path& filepath) {
        if (const auto it = shaders_.find(name); it != shaders_.end()) {
            return it->second;
        }

        auto shader = std::make_shared<Shader>(filepath, include_root_);
        if (!shader->valid()) {
            CORE_ERROR("[ShaderLibrary] Failed to load shader '{}' from '{}'", name, filepath.string());
            return nullptr;
        }

        shaders_.emplace(std::string(name), shader);
        return shader;
    }

    std::shared_ptr<Shader> ShaderLibrary::load(const std::filesystem::path& filepath) {
        return load(filepath.stem().string(), filepath);
    }

    bool ShaderLibrary::reload(const std::string_view name) {
        const auto it = shaders_.find(name);
        if (it == shaders_.end()) {
            CORE_ERROR("[ShaderLibrary] Cannot reload shader '{}': not found", name);
            return false;
        }
        return it->second->reload();
    }

    void ShaderLibrary::reload_all() {
        for (const auto& shader : shaders_ | std::views::values) {
            if (shader) {
                shader->reload();
            }
        }
    }

    void ShaderLibrary::clear() {
        shaders_.clear();
    }

    void ShaderLibrary::clear_unused() {
        std::erase_if(shaders_, [](const auto& pair) {
            return pair.second.use_count() == 1;
        });
    }

    std::shared_ptr<Shader> ShaderLibrary::get(const std::string_view name) const {
        const auto it = shaders_.find(name);
        if (it == shaders_.end()) {
            CORE_ERROR("[ShaderLibrary] Shader '{}' not found", name);
            return nullptr;
        }
        return it->second;
    }

    bool ShaderLibrary::exists(const std::string_view name) const {
        return shaders_.contains(name);
    }
}
