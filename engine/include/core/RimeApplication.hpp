//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "Config.hpp"
#include "asset/AssetManager.hpp"
#include "audio/AudioSystem.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/ShaderLibrary.hpp"
#include "scene/SceneManager.hpp"

namespace engine {
    class Event;
    class Layer;
    class LayerStack;

    class RimeApplication {
    public:
        explicit RimeApplication(std::string_view title = config::ENGINE_TITLE);
        virtual ~RimeApplication();

        int run();
        void close() { running_ = false; }

        void on_event(Event& event);

        static RimeApplication& get() { return *instance_; }
        [[nodiscard]] Window& window() const { return *window_; }
        [[nodiscard]] SystemContext& context() const { return *context_; }

    protected:
        virtual void init(SystemContext& context) {}

        void push_layer(std::unique_ptr<Layer> layer) const;
        void push_overlay(std::unique_ptr<Layer> overlay) const;

    private:
        void shutdown();

        std::string title_;
        std::unique_ptr<Window> window_;
        std::unique_ptr<LayerStack> layers_;
        std::unique_ptr<SystemContext> context_;

        // Core Subsystems
        AssetManager asset_manager_;
        SceneManager scene_manager_;
        AudioSystem audio_system_;
        ShaderLibrary shader_library_;
        RenderContext render_context_;
        SceneRenderer scene_renderer_;

        bool running_ = true;
        static RimeApplication* instance_;
    };
}
