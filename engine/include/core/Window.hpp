//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "core/Config.hpp"
#include "event/WindowEvents.hpp"

namespace engine {
    class Event;
    struct AppSpecs;

    struct WindowNativeData {
        std::string title;
        int width                                  = 0;
        int height                                 = 0;
        std::function<void(Event&)> event_callback = nullptr;
    };

    class Window {
    public:
        using EventCallbackFunc = std::function<void(Event&)>;

        explicit Window(std::string_view title);
        ~Window();

        Window(const Window&)            = delete;
        Window& operator=(const Window&) = delete;

        void set_title(const std::string& title);
        [[nodiscard]] const std::string& title() const { return data_.title; }
        void set_event_callback(const EventCallbackFunc& callback);

        void minimize();
        void maximize();
        void restore();
        [[nodiscard]] bool maximized() const;
        [[nodiscard]] bool minimized() const;

        void set_vsync(bool enabled);
        [[nodiscard]] bool vsync() const { return config::IS_VSYNC; }

        [[nodiscard]] float monitor_dpi_scale() const;
        [[nodiscard]] float aspect_ratio() const { return data_.height > 0 ? static_cast<float>(data_.width) / static_cast<float>(data_.height) : 1.0f; }
        [[nodiscard]] uint32_t width() const { return data_.width; }
        [[nodiscard]] uint32_t height() const { return data_.height; }

        /** @brief Returns the raw window reference */
        [[nodiscard]] void* native() const { return window_handle_; }
        [[nodiscard]] bool valid() const { return window_handle_ != nullptr; }

        void save_config() const;

    private:
        void update_dimensions();

        WindowNativeData data_;
        void* window_handle_ = nullptr;
    };
}