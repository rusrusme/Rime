//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "asset/AssetManager.hpp"

#include <algorithm>
#include <ranges>

#include "asset/MetafileHandler.hpp"
#include "audio/AudioSystem.hpp"
#include "core/Log.hpp"
#include "render/Mesh.hpp"
#include "render/MeshLoader.hpp"
#include "render/Texture.hpp"
#include "render/shader/ShaderLibrary.hpp"

namespace engine {
    void AssetManager::init(ShaderLibrary& shaders, AudioSystem& audio) {
        shaders_ = &shaders;
        audio_ = &audio;
        MetafileHandler::register_defaults();
        register_primitives();

        register_loader<Mesh>([](AssetManager&, const AssetMetadata& meta) -> std::shared_ptr<Mesh> {
            if (meta.type != Asset::MESH) return nullptr;

            if (meta.virtual_path.starts_with("primitive://")) {
                if (meta.virtual_path == "primitive://cube") return Mesh::create_cube();
                if (meta.virtual_path == "primitive://plane") return Mesh::create_plane();
                if (meta.virtual_path == "primitive://circle") return Mesh::create_circle();
                if (meta.virtual_path == "primitive://sphere") return Mesh::create_sphere();
                if (meta.virtual_path == "primitive://cylinder") return Mesh::create_cylinder();
                if (meta.virtual_path == "primitive://pyramid") return Mesh::create_pyramid();

                CORE_ERROR("[AssetManager] Unknown primitive type: '{}'", meta.virtual_path);
                return nullptr;
            }

            auto loaded_mesh = MeshLoader::load(meta.filepath);
            if (!loaded_mesh) {
                CORE_ERROR("[AssetManager] Failed to load mesh from '{}'", meta.filepath.string());
            }
            return loaded_mesh;
        });

        register_loader<Texture2D>([](AssetManager&, const AssetMetadata& meta) -> std::shared_ptr<Texture2D> {
            if (meta.type != Asset::TEXTURE) return nullptr;

            auto texture = std::make_shared<Texture2D>(meta.filepath);
            if (!texture->valid()) {
                CORE_ERROR("[AssetManager] Failed to load texture from '{}'", meta.filepath.string());
                return nullptr;
            }
            return texture;
        });

        register_loader<Shader>([](AssetManager& assets, const AssetMetadata& meta) -> std::shared_ptr<Shader> {
            if (meta.type != Asset::SHADER) return nullptr;

            ShaderLibrary* shader_lib = assets.shaders();
            if (!shader_lib) {
                CORE_ERROR("[AssetManager] Cannot load Shader: ShaderLibrary is not initialized");
                return nullptr;
            }

            const std::string& key = meta.virtual_path.empty() ? meta.filepath.generic_string() : meta.virtual_path;
            return shader_lib->load(key, meta.filepath);
        });
    }

    void AssetManager::shutdown() {
        clear();
        mounts_.clear();
        pools_.clear();
        loaders_.clear();
        shaders_ = nullptr;
        audio_ = nullptr;
    }

    void AssetManager::mount(const std::string_view scheme, const std::filesystem::path& directory, const bool generate_meta) {
        const std::string clean_scheme = normalize_scheme(scheme);
        if (clean_scheme.empty()) {
            CORE_ERROR("[AssetManager] Cannot mount empty scheme");
            return;
        }

        const std::filesystem::path normalized_dir = directory.lexically_normal();
        if (!std::filesystem::exists(normalized_dir) || !std::filesystem::is_directory(normalized_dir)) {
            CORE_WARN("[AssetManager] Mount '{}' aborted: Directory '{}' does not exist", clean_scheme, normalized_dir.string());
            return;
        }

        mounts_[clean_scheme] = normalized_dir;
        CORE_INFO("[AssetManager] Mounting '{}://' -> '{}'", clean_scheme, normalized_dir.string());

        size_t loaded_count = 0;
        size_t skipped_count = 0;

        for (const auto& entry : std::filesystem::recursive_directory_iterator(normalized_dir)) {
            if (!entry.is_regular_file()) continue;
            const auto& file_path = entry.path();
            if (!MetafileHandler::is_asset_file(file_path)) continue;

            std::error_code ec;
            const auto rel_path = std::filesystem::relative(file_path, normalized_dir, ec);
            if (ec) {
                CORE_WARN("[AssetManager] Failed to compute relative path for '{}'", file_path.string());
                skipped_count++;
                continue;
            }

            const std::string vpath = clean_scheme + "://" + rel_path.generic_string();
            AssetMetadata meta = MetafileHandler::resolve(file_path, generate_meta);

            // Deterministic handle for read-only / meta-less mounts (e.g. engine://)
            if (meta.handle == 0 && meta.type.valid() && !generate_meta) {
                meta.handle = UUID::from_string(vpath);
            }

            if (meta.valid()) {
                meta.virtual_path = vpath;

                if (auto it = asset_registry_.find(meta.handle);
                    it != asset_registry_.end() && it->second.virtual_path != meta.virtual_path) {
                    CORE_WARN("[AssetManager] Handle collision! {} for '{}' conflicts with '{}'",
                              static_cast<uint64_t>(meta.handle), meta.virtual_path, it->second.virtual_path);
                }

                asset_registry_[meta.handle] = meta;
                path_to_handle_map_[meta.virtual_path] = meta.handle;
                loaded_count++;

                CORE_TRACE("Registered asset: '{}' [Handle: {}]", meta.virtual_path, static_cast<uint64_t>(meta.handle));
            }
            else {
                CORE_WARN("[AssetManager] Skipped '{}': Failed to resolve metadata", file_path.string());
                skipped_count++;
            }
        }

        CORE_INFO("[AssetManager] Mount '{}://' complete: {} loaded ({} skipped), {} total",
                  clean_scheme, loaded_count, skipped_count, asset_registry_.size());
    }

    std::filesystem::path AssetManager::resolve_path(const std::string_view virtual_path) const {
        const std::string normalized = normalize_virtual_path(virtual_path);
        const size_t sep = normalized.find("://");
        if (sep == std::string::npos) {
            return std::filesystem::path(normalized).lexically_normal();
        }

        const std::string scheme = normalized.substr(0, sep);
        const std::string rel = normalized.substr(sep + 3);

        const auto it = mounts_.find(scheme);
        if (it == mounts_.end()) {
            CORE_WARN("[AssetManager] Unknown mount scheme '{}' in '{}'", scheme, normalized);
            return {};
        }

        return (it->second / rel).lexically_normal();
    }

    void AssetManager::register_extension(const std::string_view extension, const AssetType type, const std::string_view type_name) {
        MetafileHandler::register_extension(extension, type, type_name);
    }

    void AssetManager::unload(const AssetHandle handle) {
        for (auto& asset_pool : pools_ | std::views::values) {
            asset_pool->remove(handle);
        }

        if (auto it = asset_registry_.find(handle); it != asset_registry_.end() && it->second.runtime_only) {
            if (!it->second.virtual_path.empty()) {
                path_to_handle_map_.erase(it->second.virtual_path);
            }
            asset_registry_.erase(it);
        }
    }

    void AssetManager::clear_cache() {
        for (auto& asset_pool : pools_ | std::views::values) {
            asset_pool->clear();
        }
    }

    void AssetManager::clear() {
        clear_cache();
        asset_registry_.clear();
        path_to_handle_map_.clear();
        primitives_registered_ = false;
    }

    const AssetMetadata& AssetManager::metadata(const AssetHandle handle) const {
        if (auto it = asset_registry_.find(handle); it != asset_registry_.end()) {
            return it->second;
        }
        return null_metadata_;
    }

    const AssetMetadata& AssetManager::metadata(const std::string_view virtual_path) const {
        return metadata(handle(virtual_path));
    }

    AssetHandle AssetManager::handle(const std::string_view virtual_path) const {
        const std::string normalized = normalize_virtual_path(virtual_path);
        if (auto it = path_to_handle_map_.find(normalized); it != path_to_handle_map_.end()) {
            return it->second;
        }
        return {0};
    }

    std::filesystem::path AssetManager::path(const AssetHandle handle) const {
        const auto& meta = metadata(handle);
        return meta.valid() ? meta.filepath : std::filesystem::path{};
    }

    std::string AssetManager::normalize_scheme(std::string_view scheme) {
        if (const size_t pos = scheme.find("://"); pos != std::string_view::npos) {
            scheme = scheme.substr(0, pos);
        }
        return std::string(scheme);
    }

    std::string AssetManager::normalize_virtual_path(const std::string_view virtual_path) {
        std::string out(virtual_path);
        std::ranges::replace(out, '\\', '/');
        return out;
    }

    void AssetManager::register_primitives() {
        if (primitives_registered_) return;
        primitives_registered_ = true;

        auto register_primitive = [this](const std::string& virtual_path, const uint64_t fixed_id) {
            const AssetHandle handle(fixed_id);
            AssetMetadata meta{
                .handle       = handle,
                .type         = Asset::MESH,
                .filepath     = {},
                .virtual_path = virtual_path
            };
            asset_registry_[handle] = meta;
            path_to_handle_map_[virtual_path] = handle;
        };

        register_primitive("primitive://plane", 1);
        register_primitive("primitive://circle", 2);
        register_primitive("primitive://cube", 3);
        register_primitive("primitive://sphere", 4);
        register_primitive("primitive://cylinder", 5);
        register_primitive("primitive://pyramid", 6);
    }
}
