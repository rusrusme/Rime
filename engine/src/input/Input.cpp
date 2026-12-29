//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "input/Input.hpp"

#include <unordered_map>
#include <imgui.h>

#include "core/RimeApplication.hpp"
#include "core/WindowSystem.hpp"

namespace engine {
    bool Input::mouse_captured() {
        if (!ImGui::GetCurrentContext()) {
            return false;
        }
        return ImGui::GetIO().WantCaptureMouse;
    }

    bool Input::keyboard_captured() {
        if (!ImGui::GetCurrentContext()) {
            return false;
        }
        return ImGui::GetIO().WantTextInput;
    }

    bool Input::mouse_button_pressed(const int key) {
        auto* window = RimeApplication::get().window().native();
        return window::mouse_button_pressed(window, key);
    }

    glm::vec2 Input::mouse_position() {
        auto* window = RimeApplication::get().window().native();
        double x, y;
        window::mouse_position(window, &x, &y);
        return {static_cast<float>(x), static_cast<float>(y)};
    }

    float Input::mouse_x() {
        return mouse_position().x;
    }

    float Input::mouse_y() {
        return mouse_position().y;
    }

    bool Input::key_pressed(const int key) {
        auto* window = RimeApplication::get().window().native();
        return window::key_pressed(window, key);
    }

    bool Input::key_pressed_once(const int key) {
        if (keyboard_captured()) {
            return false;
        }

        static std::unordered_map<int, bool> key_states;
        auto* window = RimeApplication::get().window().native();
        if (!window) return false;

        const bool is_pressed = window::key_pressed(window, key);
        bool& was_pressed_last_frame = key_states[key];

        if (is_pressed && !was_pressed_last_frame) {
            was_pressed_last_frame = true;
            return true;
        }

        if (!is_pressed) {
            was_pressed_last_frame = false;
        }

        return false;
    }
}
