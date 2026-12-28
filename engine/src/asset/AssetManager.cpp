//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "asset/AssetManager.hpp"

#include <algorithm>

#include "asset/MetafileHandler.hpp"
#include "core/Log.hpp"
#include "render/MaterialSerializer.hpp"
#include "render/Mesh.hpp"
#include "render/MeshLoader.hpp"
#include "render/Texture.hpp"
#include "render/ShaderLibrary.hpp"

namespace engine {
    namespace {
        std::string normalize_scheme(std::string_view scheme) {
            if (const size_t pos = scheme.find("://"); pos != std::string_view::npos) {
                scheme = scheme.substr(0, pos);
            }
            return std::string(scheme);
        }
    }

    void AssetManager::init(ShaderLibrary& shaders) {
        MetafileHandler::register_defaults();
        register_primitives();

        register_loader<Mesh>([](const AssetMetadata& meta) -> std::shared_ptr<Mesh> {
            if (meta.type != Asset::MESH) return nullptr;

            if (meta.virtual_path.starts_with("primitive://")) {
                if (meta.virtual_path == "primitive://cube") return Mesh::create_cube();
                if (meta.virtual_path == "primitive://plane") return Mesh::create_plane();
                if (meta.virtual_path == "primitive://circle") return Mesh::create_circle();
                if (meta.virtual_path == "primitive://sphere") return Mesh::create_sphere();
                if (meta.virtual_path == "primitive://cylinder") return Mesh::create_cylinder();
                if (meta.virtual_path == "primitive://pyramid") return Mesh::create_pyramid();

                CORE_ERROR("[AssetManager] Unknown primitive: '{}'", meta.virtual_path);
                return nullptr;
            }

            auto mesh = MeshLoader::load(meta.filepath);
            if (!mesh) {
                CORE_ERROR("[AssetManager] Failed to load mesh '{}'", meta.filepath.string());
            }
            return mesh;
        });

        register_loader<Material>([this](const AssetMetadata& meta) -> std::shared_ptr<Material> {
            if (meta.type != Asset::MATERIAL) return nullptr;
            return MaterialSerializer::load(meta.filepath, *this);
        });

        register_loader<Texture2D>([](const AssetMetadata& meta) -> std::shared_ptr<Texture2D> {
            if (meta.type != Asset::TEXTURE) return nullptr;

            auto texture = std::make_shared<Texture2D>(meta.filepath);
            if (!texture->valid()) {
                CORE_ERROR("[AssetManager] Failed to load texture '{}'", meta.filepath.string());
                return nullptr;
            }
            return texture;
        });

        register_loader<Shader>([&shaders](const AssetMetadata& meta) -> std::shared_ptr<Shader> {
            if (meta.type != Asset::SHADER) return nullptr;

            const std::string& key = meta.virtual_path.empty() ? meta.filepath.generic_string() : meta.virtual_path;
            return shaders.load(key, meta.filepath);
        });
    }

    void AssetManager::shutdown() {
        cache_.clear();
        registry_.clear();
        path_to_handle_.clear();
        mounts_.clear();
        loaders_.clear();
    }

    void AssetManager::mount(const std::string_view scheme, const std::filesystem::path& directory, const MountOptions options) {
        const std::string clean_scheme = normalize_scheme(scheme);
        if (clean_scheme.empty()) {
            CORE_ERROR("[AssetManager] Cannot mount empty scheme");
            return;
        }

        const std::filesystem::path root = directory.lexically_normal();
        if (!std::filesystem::exists(root) || !std::filesystem::is_directory(root)) {
            CORE_WARN("[AssetManager] Mount '{}' aborted: '{}' does not exist", clean_scheme, root.string());
            return;
        }

        // Clear previous entries if remounting the same scheme (e.g. switching projects)
        if (mounts_.contains(clean_scheme)) {
            const std::string prefix = clean_scheme + "://";
            for (auto it = registry_.begin(); it != registry_.end();) {
                if (it->second.virtual_path.starts_with(prefix)) {
                    cache_.erase(it->first);
                    path_to_handle_.erase(it->second.virtual_path);
                    it = registry_.erase(it);
                }
                else {
                    ++it;
                }
            }
        }

        mounts_[clean_scheme] = MountEntry{.root = root, .read_only = options.read_only};
        CORE_INFO("[AssetManager] Mounting '{}://' -> '{}'", clean_scheme, root.string());

        const bool should_generate_meta = options.generate_meta && !options.read_only;
        size_t loaded_count             = 0;
        size_t skipped_count            = 0;

        for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
            if (!entry.is_regular_file()) continue;
            const auto& file_path = entry.path();
            if (!MetafileHandler::is_asset_file(file_path)) continue;

            std::error_code ec;
            const auto rel_path = std::filesystem::relative(file_path, root, ec);
            if (ec) {
                CORE_WARN("[AssetManager] Failed to compute relative path for '{}'", file_path.string());
                skipped_count++;
                continue;
            }

            const std::string v_path = clean_scheme + "://" + rel_path.generic_string();
            AssetMetadata meta       = MetafileHandler::resolve(file_path, should_generate_meta);

            if (meta.handle == 0 && meta.type.valid() && !should_generate_meta) {
                meta.handle = UUID::from_string(v_path);
            }

            if (!meta.valid()) {
                CORE_WARN("[AssetManager] Skipped '{}': invalid metadata", file_path.string());
                skipped_count++;
                continue;
            }

            meta.virtual_path = v_path;
            meta.read_only    = options.read_only;

            if (const auto it = registry_.find(meta.handle);
                it != registry_.end() && it->second.virtual_path != meta.virtual_path) {
                CORE_WARN("[AssetManager] Handle collision: {} for '{}' conflicts with '{}'",
                          static_cast<uint64_t>(meta.handle), meta.virtual_path, it->second.virtual_path);
            }

            registry_[meta.handle]             = meta;
            path_to_handle_[meta.virtual_path] = meta.handle;
            loaded_count++;

            CORE_TRACE("Registered asset: '{}' [Handle: {}]", meta.virtual_path, static_cast<uint64_t>(meta.handle));
        }

        CORE_INFO("[AssetManager] Mount '{}://' complete: {} loaded ({} skipped), {} total",
                  clean_scheme, loaded_count, skipped_count, registry_.size());
    }

    std::filesystem::path AssetManager::resolve_path(const std::string_view virtual_path) const {
        const std::string normalized = normalize_virtual_path(virtual_path);
        const size_t sep             = normalized.find("://");
        if (sep == std::string::npos) {
            return std::filesystem::path(normalized).lexically_normal();
        }

        const std::string scheme = normalized.substr(0, sep);
        const std::string rel    = normalized.substr(sep + 3);

        const auto it = mounts_.find(scheme);
        if (it == mounts_.end()) {
            CORE_WARN("[AssetManager] Unknown mount scheme '{}' in '{}'", scheme, normalized);
            return {};
        }

        return (it->second.root / rel).lexically_normal();
    }

    AssetHandle AssetManager::register_file(const std::string_view virtual_path, const bool generate_meta) {
        const std::string v_path = normalize_virtual_path(virtual_path);
        if (const auto it = path_to_handle_.find(v_path); it != path_to_handle_.end()) {
            return it->second;
        }

        const std::filesystem::path filepath = resolve_path(v_path);
        if (filepath.empty() || !std::filesystem::exists(filepath)) {
            CORE_WARN("[AssetManager] register_file failed: '{}' does not exist", v_path);
            return {0};
        }

        bool read_only = false;
        if (const size_t sep = v_path.find("://"); sep != std::string::npos) {
            if (const auto mount_it = mounts_.find(v_path.substr(0, sep)); mount_it != mounts_.end()) {
                read_only = mount_it->second.read_only;
            }
        }

        const bool should_generate_meta = generate_meta && !read_only;
        AssetMetadata meta              = MetafileHandler::resolve(filepath, should_generate_meta);
        if (meta.handle == 0 && meta.type.valid() && !should_generate_meta) {
            meta.handle = UUID::from_string(v_path);
        }
        if (!meta.valid()) return {0};

        meta.virtual_path       = v_path;
        meta.read_only          = read_only;
        registry_[meta.handle]  = meta;
        path_to_handle_[v_path] = meta.handle;
        return meta.handle;
    }

    void AssetManager::unload(const AssetHandle handle) {
        cache_.erase(handle);

        if (const auto it = registry_.find(handle); it != registry_.end() && it->second.runtime_only) {
            if (!it->second.virtual_path.empty()) {
                path_to_handle_.erase(it->second.virtual_path);
            }
            registry_.erase(it);
        }
    }

    AssetHandle AssetManager::handle(const std::string_view virtual_path) const {
        const std::string normalized = normalize_virtual_path(virtual_path);
        if (const auto it = path_to_handle_.find(normalized); it != path_to_handle_.end()) {
            return it->second;
        }
        return {0};
    }

    const AssetMetadata& AssetManager::metadata(const AssetHandle handle) const {
        if (const auto it = registry_.find(handle); it != registry_.end()) {
            return it->second;
        }
        return null_metadata_;
    }

    std::string AssetManager::normalize_virtual_path(const std::string_view virtual_path) {
        std::string out(virtual_path);
        std::ranges::replace(out, '\\', '/');
        return out;
    }

    void AssetManager::register_primitives() {
        auto add = [this](const std::string& v_path, const uint64_t id) {
            const AssetHandle handle(id);
            registry_[handle] = AssetMetadata{
                .handle       = handle,
                .type         = Asset::MESH,
                .filepath     = {},
                .virtual_path = v_path,
                .read_only    = true
            };
            path_to_handle_[v_path] = handle;
        };

        add("primitive://plane", 1);
        add("primitive://circle", 2);
        add("primitive://cube", 3);
        add("primitive://sphere", 4);
        add("primitive://cylinder", 5);
        add("primitive://pyramid", 6);
    }
}
