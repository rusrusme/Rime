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
    class AudioSystem;
    class ShaderLibrary;

    class AssetManager {
    public:
        template<typename T>
        using Loader = std::function<std::shared_ptr<T>(AssetManager&, const AssetMetadata&)>;

        void init(ShaderLibrary& shaders, AudioSystem& audio);
        void shutdown();

        /** @brief Mounts a physical directory under a virtual scheme (e.g. "engine", "assets") and scans it. */
        void mount(std::string_view scheme, const std::filesystem::path& directory, bool generate_meta = true);

        /** @brief Resolves a virtual path (e.g. "engine://shaders") to its physical path on disk. */
        [[nodiscard]] std::filesystem::path resolve_path(std::string_view virtual_path) const;

        void register_extension(std::string_view extension, AssetType type, std::string_view type_name);

        template<typename T>
        void register_loader(Loader<T> loader) {
            loaders_[std::type_index(typeid(T))] =
                [fn = std::move(loader)](AssetManager& assets, const AssetMetadata& meta) -> std::shared_ptr<void> {
                    return fn(assets, meta);
                };
        }

        template<typename T>
        AssetHandle emplace(std::shared_ptr<T> asset,
                            AssetType type = AssetType(typeid(T).name()),
                            std::string_view virtual_path = {}) {
            if (!asset) return {0};

            const std::string normalized = normalize_virtual_path(virtual_path);
            AssetHandle handle;
            AssetMetadata meta{
                .handle       = handle,
                .type         = type.valid() ? type : AssetType(typeid(T).name()),
                .filepath     = {},
                .virtual_path = normalized,
                .runtime_only = true
            };

            asset_registry_[handle] = meta;
            if (!normalized.empty()) {
                path_to_handle_map_[normalized] = handle;
            }

            pool<T>().items[handle] = std::move(asset);
            return handle;
        }

        template<typename T>
        std::shared_ptr<T> get(AssetHandle handle) {
            if (handle == 0) return nullptr;

            auto& typed_pool = pool<T>();
            if (auto it = typed_pool.items.find(handle); it != typed_pool.items.end()) {
                return it->second;
            }

            const auto& meta = metadata(handle);
            if (!meta.valid() || meta.runtime_only) {
                return nullptr;
            }

            auto loader_it = loaders_.find(std::type_index(typeid(T)));
            if (loader_it == loaders_.end()) {
                CORE_ERROR("[AssetManager] No loader registered for asset '{}'", meta.virtual_path);
                return nullptr;
            }

            auto loaded = std::static_pointer_cast<T>(loader_it->second(*this, meta));
            if (loaded) {
                typed_pool.items[handle] = loaded;
            }
            return loaded;
        }

        template<typename T>
        std::shared_ptr<T> get(std::string_view virtual_path) {
            return get<T>(handle(virtual_path));
        }

        template<typename T>
        [[nodiscard]] bool has(AssetHandle handle) const {
            const auto* typed_pool = find_pool<T>();
            return typed_pool && typed_pool->items.contains(handle);
        }

        void unload(AssetHandle handle);
        void clear_cache();
        void clear();

        [[nodiscard]] ShaderLibrary* shaders() const { return shaders_; }
        [[nodiscard]] AudioSystem* audio() const { return audio_; }
        [[nodiscard]] bool contains(AssetHandle handle) const { return asset_registry_.contains(handle); }
        [[nodiscard]] const AssetMetadata& metadata(AssetHandle handle) const;
        [[nodiscard]] const AssetMetadata& metadata(std::string_view virtual_path) const;
        [[nodiscard]] AssetHandle handle(std::string_view virtual_path) const;
        [[nodiscard]] std::filesystem::path path(AssetHandle handle) const;
        [[nodiscard]] const std::unordered_map<AssetHandle, AssetMetadata>& registry() const { return asset_registry_; }

    private:
        struct AssetPool {
            virtual ~AssetPool() = default;
            virtual void remove(AssetHandle handle) = 0;
            virtual void clear() = 0;
        };

        template<typename T>
        struct TypedAssetPool : AssetPool {
            std::unordered_map<AssetHandle, std::shared_ptr<T>> items;

            void remove(AssetHandle handle) override { items.erase(handle); }
            void clear() override { items.clear(); }
        };

        template<typename T>
        TypedAssetPool<T>& pool() {
            const std::type_index key(typeid(T));
            auto it = pools_.find(key);
            if (it == pools_.end()) {
                auto created = std::make_unique<TypedAssetPool<T>>();
                auto* ptr = created.get();
                pools_[key] = std::move(created);
                return *ptr;
            }
            return static_cast<TypedAssetPool<T>&>(*it->second);
        }

        template<typename T>
        const TypedAssetPool<T>* find_pool() const {
            auto it = pools_.find(std::type_index(typeid(T)));
            if (it == pools_.end()) return nullptr;
            return static_cast<const TypedAssetPool<T>*>(it->second.get());
        }

        static std::string normalize_scheme(std::string_view scheme);
        static std::string normalize_virtual_path(std::string_view virtual_path);
        void register_primitives();

        using ErasedLoader = std::function<std::shared_ptr<void>(AssetManager&, const AssetMetadata&)>;

        ShaderLibrary* shaders_{nullptr};
        AudioSystem* audio_{nullptr};
        bool primitives_registered_{false};

        std::unordered_map<std::string, std::filesystem::path> mounts_;
        std::unordered_map<AssetHandle, AssetMetadata> asset_registry_;
        std::unordered_map<std::string, AssetHandle> path_to_handle_map_;
        std::unordered_map<std::type_index, std::unique_ptr<AssetPool>> pools_;
        std::unordered_map<std::type_index, ErasedLoader> loaders_;

        inline static AssetMetadata null_metadata_{};
    };
}
