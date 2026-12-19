//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "Config.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"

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
        // TODO

        bool running_ = true;
        static RimeApplication* instance_;
    };
}
