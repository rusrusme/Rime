//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "render/ShaderLibrary.hpp"

#include <algorithm>
#include <ranges>
#include <utility>

#include "core/Log.hpp"

namespace engine {
    ShaderLibrary::ShaderLibrary(std::filesystem::path include_root) {
        add_include_root(std::move(include_root));
    }

    void ShaderLibrary::set_path_resolver(PathResolver resolver) {
        path_resolver_ = std::move(resolver);
    }

    void ShaderLibrary::add_include_root(std::filesystem::path include_root) {
        if (include_root.empty()) return;
        include_root = include_root.lexically_normal();
        if (std::ranges::find(include_roots_, include_root) == include_roots_.end()) {
            include_roots_.push_back(std::move(include_root));
        }
    }

    void ShaderLibrary::clear_include_roots() {
        include_roots_.clear();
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

    std::shared_ptr<Shader> ShaderLibrary::load(const std::string_view name,
                                                const std::filesystem::path& filepath,
                                                std::vector<ShaderDefine> defines) {
        if (const auto it = shaders_.find(name); it != shaders_.end()) {
            return it->second;
        }

        const std::filesystem::path resolved = resolve_path(filepath);
        if (resolved.empty()) {
            CORE_ERROR("[ShaderLibrary] Failed to resolve shader path '{}' for '{}'", filepath.string(), name);
            return nullptr;
        }

        auto shader = std::make_shared<Shader>(resolved, include_roots_, std::move(defines));
        if (!shader->valid()) {
            CORE_ERROR("[ShaderLibrary] Failed to load shader '{}' from '{}'", name, resolved.string());
            return nullptr;
        }

        shaders_.emplace(std::string(name), shader);
        return shader;
    }

    std::shared_ptr<Shader> ShaderLibrary::load(const std::filesystem::path& filepath) {
        return load(filepath.stem().string(), filepath);
    }

    uint32_t ShaderLibrary::reload_modified() {
        uint32_t reloaded = 0;
        for (const auto& [name, shader] : shaders_) {
            if (shader && shader->needs_reload()) {
                if (shader->reload(include_roots_)) {
                    CORE_INFO("[ShaderLibrary] Hot-reloaded modified shader '{}'", name);
                    ++reloaded;
                }
            }
        }
        return reloaded;
    }

    bool ShaderLibrary::reload(const std::string_view name) {
        const auto it = shaders_.find(name);
        if (it == shaders_.end()) {
            CORE_ERROR("[ShaderLibrary] Cannot reload shader '{}': not found", name);
            return false;
        }
        return it->second->reload(include_roots_);
    }

    void ShaderLibrary::reload_all() {
        for (const auto& shader : shaders_ | std::views::values) {
            if (shader) {
                shader->reload(include_roots_);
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

    std::filesystem::path ShaderLibrary::resolve_path(const std::filesystem::path& filepath) const {
        if (!path_resolver_) {
            return filepath;
        }
        const std::string raw = filepath.generic_string();
        if (raw.find("://") != std::string::npos) {
            return path_resolver_(raw);
        }
        return filepath;
    }
}
