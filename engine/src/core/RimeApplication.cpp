//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "core/RimeApplication.hpp"

#include <ranges>
#include <utility>

#include "LayerStack.hpp"
#include "core/FrameLimiter.hpp"
#include "core/Instrumentor.hpp"
#include "core/Timestep.hpp"
#include "core/WindowSystem.hpp"
#include "event/EventQueue.hpp"
// #include "util/platform/PlatformEnvironment.hpp"

namespace engine {
    RimeApplication::RimeApplication(std::string_view title)
        : title_(title.data()),
          layers_(std::make_unique<LayerStack>()) {
        PROFILE_BEGIN_SESSION("Engine Profile");
        instance_ = this;
    }

    RimeApplication::~RimeApplication() = default;

    int RimeApplication::run() {
        PROFILE_FUNCTION();

        Log::init();
        config::load();

        // TODO: Due to scripting removed it's technically not needed anymore
        // platform::init_build_environment();

        if (!window::init()) {
            CORE_CRITICAL("Application initialization failed: Could not initialize window");
            return 1;
        }

        window_ = std::make_unique<Window>(title_);
        if (!window_->valid()) {
            CORE_CRITICAL("Application initialization failed: Could not create window");
            window::shutdown();
            return 1;
        }
        window_->set_event_callback([this](Event& event) { on_event(event); });
        bool window_shown = false;

        if (!render_context_.init(window::proc_address)) {
            CORE_CRITICAL("Application initialization failed: Could not initialize RenderContext");
            window_.reset();
            window::shutdown();
            return 1;
        }
        render_context_.set_viewport(window_->width(), window_->height());

        // Initialize core systems
        audio_system_.init();

        asset_manager_.init(shader_library_);
        asset_manager_.mount("engine", ENGINE_DATA_DIRECTORY, false);

        shader_library_.set_path_resolver([this](const std::string_view path) {
            return asset_manager_.resolve_path(path);
        });
        shader_library_.add_include_root(asset_manager_.resolve_path("engine://shaders"));

        scene_renderer_.init(render_context_, shader_library_);

        context_ = std::make_unique<SystemContext>(
            *window_,
            asset_manager_,
            scene_manager_,
            audio_system_,
            shader_library_,
            render_context_,
            scene_renderer_
        );

        // Hook for derived applications
        init(*context_);

        // TODO Remove hardcoded assets folder. Add this to the Editor (File -> Open Project)
        PROFILE_START("Application::run - Assets");
        asset_manager_.mount("assets", "assets", true);
        PROFILE_END();

        CORE_INFO("Attaching layers...");
        for (const auto& layer : *layers_) {
            layer->on_attach(*context_);
        }

        CORE_INFO("Startup complete");

        Clock clock;
        FrameLimiter frame_limiter;

        // Run core loop
        while (running_) {
            const float delta_time = clock.update();

            // Update pass
            PROFILE_START("Application::run - Update");
            for (const auto& layer : *layers_) {
                layer->on_update(*context_, delta_time);
            }
            PROFILE_END();

            // Render pass
            PROFILE_START("Application::run - Render");
            for (const auto& layer : *layers_) {
                layer->on_render(*context_, delta_time);
            }
            PROFILE_END();

            // Window pass
            window::swap_buffers(window_->native());
            if (!window_shown) {
                window::show(window_->native());
                window_shown = true;
            }
            window::poll_events();

            EventQueue::dispatch_all();
            frame_limiter.limit();
        }
        // In reverse
        CORE_INFO("Detaching layers...");
        for (auto& layer : std::views::reverse(*layers_)) {
            layer->on_detach(*context_);
        }

        shutdown();
        return 0;
    }

    void RimeApplication::on_event(Event& event) {
        EventDispatcher dispatcher(event);
        dispatcher.dispatch<WindowClosedEvent>([this](const WindowClosedEvent& e) {
            CORE_INFO("Event received: {}", e.name());
            close();
            return true;
        });

        dispatcher.dispatch<WindowResizedEvent>([this](const WindowResizedEvent& e) {
            CORE_TRACE("Event received: {} ({}x{})", e.name(), e.width(), e.height());
            render_context_.set_viewport(e.width(), e.height());
            return false; // Forward to layer
        });

        // From top to bottom
        for (auto& layer : std::views::reverse(*layers_)) {
            if (event.handled) {
                break; // Event consumed
            }
            layer->on_event(*context_, event);
        }
    }

    void RimeApplication::push_layer(std::unique_ptr<Layer> layer) const {
        layers_->push_layer(std::move(layer));
    }

    void RimeApplication::push_overlay(std::unique_ptr<Layer> overlay) const {
        layers_->push_overlay(std::move(overlay));
    }

    void RimeApplication::shutdown() {
        CORE_INFO("Shutting down...");

        layers_.reset();

        context_->clear_user_systems();

        scene_manager_.shutdown();
        asset_manager_.shutdown();
        shader_library_.clear();
        audio_system_.shutdown(*context_);
        scene_renderer_.shutdown();
        render_context_.shutdown();

        context_.reset();
        window_.reset();

        config::save();
        window::shutdown();
    }

    RimeApplication* RimeApplication::instance_ = nullptr;
}
