//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "core/Window.hpp"

#include "WindowSystem.hpp"
#include "core/RimeApplication.hpp"
#include "core/Config.hpp"
#include "core/Log.hpp"

namespace engine {
    Window::Window(std::string_view title) : data_{
        .title  = title.data(),
        .width  = config::WINDOW_WIDTH,
        .height = config::WINDOW_HEIGHT,
    } {
        CORE_INFO("Creating window '{0}' ({1}x{2})", data_.title, data_.width, data_.height);

        window_handle_ = window::create(
            data_.width,
            data_.height,
            data_.title.c_str(),
            &data_
        );
        if (!window_handle_) {
            CORE_CRITICAL("Could not create window");
            return;
        }

        if (config::WINDOW_X >= 0 && config::WINDOW_Y >= 0) {
            window::position(window_handle_, config::WINDOW_X, config::WINDOW_Y);
        }
        if (config::IS_MAXIMIZED) {
            window::maximize(window_handle_);
        }

        window::make_context_current(window_handle_);

        update_dimensions();
    }

    Window::~Window() {
        if (window_handle_) {
            save_config();
            window::destroy(window_handle_);
            window_handle_ = nullptr;
        }
    }

    void Window::set_title(const std::string& title) {
        data_.title = title;
        if (window_handle_) {
            window::set_title(window_handle_, data_.title.c_str());
        }
    }

    void Window::set_event_callback(const EventCallbackFunc& callback) {
        data_.event_callback = callback;
    }

    void Window::minimize() {
        if (window_handle_) window::minimize(window_handle_);
    }

    void Window::maximize() {
        if (window_handle_) window::maximize(window_handle_);
    }

    void Window::restore() {
        if (window_handle_) window::restore(window_handle_);
    }

    bool Window::maximized() const {
        return window_handle_ ? window::maximized(window_handle_) : false;
    }

    bool Window::minimized() const {
        return window_handle_ ? window::minimized(window_handle_) : false;
    }

    void Window::set_vsync(const bool enabled) {
        config::IS_VSYNC = enabled;
        window::set_vsync(enabled);
    }

    float Window::monitor_dpi_scale() const {
        if (!window_handle_) return 1.0f;
        return window::monitor_dpi_scale();
    }

    void Window::save_config() const {
        if (!window_handle_) return;

        const bool is_minimized = window::minimized(window_handle_);
        const bool is_max       = window::maximized(window_handle_);

        config::IS_MAXIMIZED = is_max;

        if (!is_minimized && !is_max) {
            window::position(window_handle_, &config::WINDOW_X, &config::WINDOW_Y);
            window::size(window_handle_, &config::WINDOW_WIDTH, &config::WINDOW_HEIGHT);
        }
    }

    void Window::update_dimensions() {
        if (window_handle_) {
            window::framebuffer_size(window_handle_, &data_.width, &data_.height);
        }
    }
}