//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <memory>
#include <ranges>
#include <typeindex>
#include <vector>
#include <unordered_map>

#include "core/Assertions.hpp"

namespace engine {
    class SceneRenderer;
    class Window;
    class AssetManager;
    class SceneManager;
    class AudioSystem;
    class ShaderLibrary;
    class RenderContext;

    struct SystemContext {
        Window& window;
        AssetManager& assets;
        SceneManager& scenes;
        AudioSystem& audio;
        ShaderLibrary& shaders;
        RenderContext& render_context;
        SceneRenderer& renderer;

        SystemContext(Window& window,
                      AssetManager& assets,
                      SceneManager& scenes,
                      AudioSystem& audio,
                      ShaderLibrary& shaders,
                      RenderContext& render_context,
                      SceneRenderer& renderer)
            : window(window),
              assets(assets),
              scenes(scenes),
              audio(audio),
              shaders(shaders),
              render_context(render_context),
              renderer(renderer) {}

        /// Dynamic user-application services
        template<typename T, typename... Args>
        T& emplace(Args&&... args) {
            const auto type = std::type_index(typeid(T));
            auto instance   = std::make_shared<T>(std::forward<Args>(args)...);
            if (!user_systems_.contains(type)) {
                registration_order_.push_back(type);
            }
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

        void clear_user_systems() {
            for (const auto& type : std::views::reverse(registration_order_)) {
                user_systems_.erase(type);
            }
            registration_order_.clear();
        }

    private:
        std::vector<std::type_index> registration_order_;
        std::unordered_map<std::type_index, std::shared_ptr<void> > user_systems_;
    };
}