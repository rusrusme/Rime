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
#include <typeindex>
#include <unordered_map>

#include "asset/Asset.hpp"
#include "core/Log.hpp"

namespace engine {
    class ShaderLibrary;

    struct MountOptions {
        bool generate_meta{true};
        bool read_only{false};
    };

    class AssetManager {
    public:
        template<typename T>
        using Loader = std::function<std::shared_ptr<T>(const AssetMetadata&)>;

        void init(ShaderLibrary& shaders);
        void shutdown();

        void mount(std::string_view scheme, const std::filesystem::path& directory, MountOptions options = {});
        [[nodiscard]] std::filesystem::path resolve_path(std::string_view virtual_path) const;

        template<typename T>
        void register_loader(Loader<T> loader) {
            loaders_[std::type_index(typeid(T))] =
                    [fn = std::move(loader)](const AssetMetadata& meta) -> std::shared_ptr<void> {
                        return fn(meta);
                    };
        }

        AssetHandle register_file(std::string_view virtual_path, bool generate_meta = true);

        template<typename T>
        AssetHandle emplace(std::shared_ptr<T> asset, AssetType type, std::string_view virtual_path = {}) {
            if (!asset) return {0};

            const std::string v_path = normalize_virtual_path(virtual_path);
            const AssetHandle handle;
            registry_[handle] = AssetMetadata{
                .handle       = handle,
                .type         = type,
                .filepath     = {},
                .virtual_path = v_path,
                .runtime_only = true
            };
            if (!v_path.empty()) {
                path_to_handle_[v_path] = handle;
            }

            cache_.insert_or_assign(handle, CachedAsset{std::type_index(typeid(T)), std::move(asset)});
            return handle;
        }

        template<typename T>
        std::shared_ptr<T> get(const AssetHandle handle) {
            if (handle == 0) return nullptr;

            const std::type_index requested_type(typeid(T));
            if (const auto it = cache_.find(handle); it != cache_.end()) {
                return it->second.type == requested_type
                           ? std::static_pointer_cast<T>(it->second.data)
                           : nullptr;
            }

            const auto& meta = metadata(handle);
            if (!meta.valid() || meta.runtime_only) return nullptr;

            const auto loader_it = loaders_.find(requested_type);
            if (loader_it == loaders_.end()) {
                CORE_ERROR("[AssetManager] No loader registered for '{}'", meta.virtual_path);
                return nullptr;
            }

            auto loaded = loader_it->second(meta);
            if (loaded) {
                cache_.emplace(handle, CachedAsset{requested_type, loaded});
            }
            return std::static_pointer_cast<T>(loaded);
        }

        template<typename T>
        std::shared_ptr<T> get(const std::string_view virtual_path) {
            return get<T>(handle(virtual_path));
        }

        void unload(AssetHandle handle);
        void clear_cache() { cache_.clear(); }

        [[nodiscard]] AssetHandle handle(std::string_view virtual_path) const;
        [[nodiscard]] const AssetMetadata& metadata(AssetHandle handle) const;
        [[nodiscard]] const std::unordered_map<AssetHandle, AssetMetadata>& registry() const { return registry_; }

    private:
        struct MountEntry {
            std::filesystem::path root;
            bool read_only{false};
        };

        struct CachedAsset {
            std::type_index type;
            std::shared_ptr<void> data;
        };

        using ErasedLoader = std::function<std::shared_ptr<void>(const AssetMetadata&)>;

        static std::string normalize_virtual_path(std::string_view virtual_path);
        void register_primitives();

        std::unordered_map<std::string, MountEntry> mounts_;
        std::unordered_map<AssetHandle, AssetMetadata> registry_;
        std::unordered_map<std::string, AssetHandle> path_to_handle_;
        std::unordered_map<AssetHandle, CachedAsset> cache_;
        std::unordered_map<std::type_index, ErasedLoader> loaders_;

        inline static AssetMetadata null_metadata_{};
    };
}
