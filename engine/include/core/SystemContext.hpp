//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <memory>
#include <typeindex>
#include <unordered_map>

#include "core/Assertions.hpp"

namespace engine {
    class Window;
    class AssetManager;
    class SceneManager;
    class AudioSystem;
    class RenderContext;

    struct SystemContext {
        Window& window;
        AssetManager& assets;
        SceneManager& scenes;
        AudioSystem& audio;
        RenderContext& render_context;

        SystemContext(Window& window,
                      AssetManager& assets,
                      SceneManager& scenes,
                      AudioSystem& audio,
                      RenderContext& render_context)
            : window(window),
              assets(assets),
              scenes(scenes),
              audio(audio),
              render_context(render_context) {}

        /// Dynamic user-application services
        template<typename T, typename... Args>
        T& emplace(Args&&... args) {
            const auto type = std::type_index(typeid(T));
            auto instance = std::make_shared<T>(std::forward<Args>(args)...);
            user_systems_[type] = instance;
            return *instance;
        }

        template<typename T>
        [[nodiscard]] T& get() {
            const auto it = user_systems_.find(std::type_index(typeid(T)));
            CORE_ASSERT(it != user_systems_.end(), "Requested service was not registered");
            return *static_cast<T*>(it->second.get());
        }

        template<typename T>
        [[nodiscard]] bool has() const noexcept {
            return user_systems_.contains(std::type_index(typeid(T)));
        }

    private:
        std::unordered_map<std::type_index, std::shared_ptr<void>> user_systems_;
    };
}
