//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/Camera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

namespace engine {
    Camera::Camera(const float fov_degrees, const float aspect_ratio, const float near_clip, const float far_clip)
        : fov_(fov_degrees), aspect_ratio_(aspect_ratio), near_clip_(near_clip), far_clip_(far_clip) {
        update_projection();
        update_camera();
    }

    void Camera::set_viewport_size(const uint32_t width, const uint32_t height) {
        if (width == 0 || height == 0) return;
        aspect_ratio_ = static_cast<float>(width) / static_cast<float>(height);
        update_projection();
    }

    void Camera::orbit(const float delta_yaw, const float delta_pitch) {
        yaw_ += delta_yaw;
        pitch_ = std::clamp(pitch_ + delta_pitch, -89.0f, 89.0f);
        update_camera();
    }

    void Camera::pan(const glm::vec2& delta) {
        const glm::vec3 fwd = forward();
        const glm::vec3 r = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
        const glm::vec3 u = glm::normalize(glm::cross(r, fwd));

        target_ += r * delta.x + u * delta.y;
        update_camera();
    }

    void Camera::zoom(const float delta) {
        constexpr float zoom_factor = 0.9f;

        if (delta > 0.0f) {
            distance_ *= std::pow(zoom_factor, delta);
        }
        else if (delta < 0.0f) {
            distance_ /= std::pow(zoom_factor, -delta);
        }

        distance_ = std::max(0.5f, distance_);
        update_camera();
    }

    Ray Camera::screen_to_ray(const glm::vec2& screen_pos, const glm::vec2& viewport_size) const noexcept {
        if (viewport_size.x <= 0.0f || viewport_size.y <= 0.0f) {
            return Ray::from_origin_direction(position_, forward());
        }

        const float ndc_x = (2.0f * screen_pos.x) / viewport_size.x - 1.0f;
        const float ndc_y = 1.0f - (2.0f * screen_pos.y) / viewport_size.y;

        glm::vec4 ray_eye = glm::inverse(projection_) * glm::vec4(ndc_x, ndc_y, -1.0f, 1.0f);
        if (std::abs(ray_eye.w) > 1e-7f) {
            ray_eye /= ray_eye.w;
        }

        const glm::vec3 ray_world = glm::vec3(glm::inverse(view_) * glm::vec4(glm::vec3(ray_eye), 0.0f));
        return Ray::from_origin_direction(position_, ray_world);
    }

    Ray Camera::screen_to_ray(const glm::vec2& screen_pos,
                              const uint32_t viewport_width,
                              const uint32_t viewport_height) const noexcept {
        return screen_to_ray(screen_pos, {static_cast<float>(viewport_width), static_cast<float>(viewport_height)});
    }

    glm::vec3 Camera::forward() const noexcept {
        const glm::vec3 dir = target_ - position_;
        const float len = glm::length(dir);
        return len > 1e-6f ? (dir / len) : glm::vec3(0.0f, 0.0f, -1.0f);
    }

    glm::vec3 Camera::right() const noexcept {
        return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
    }

    glm::vec3 Camera::up() const noexcept {
        return glm::normalize(glm::cross(right(), forward()));
    }

    void Camera::set_target(const glm::vec3& target) {
        target_ = target;
        update_camera();
    }

    void Camera::set_fov(const float fov_degrees) {
        fov_ = fov_degrees;
        update_projection();
    }

    void Camera::set_near_clip(const float near_clip) {
        near_clip_ = near_clip;
        update_projection();
    }

    void Camera::set_far_clip(const float far_clip) {
        far_clip_ = far_clip;
        update_projection();
    }

    void Camera::set_distance(const float distance) {
        distance_ = std::max(0.5f, distance);
        update_camera();
    }

    void Camera::set_aspect_ratio(const float aspect_ratio) {
        if (aspect_ratio <= 0.0f) return;
        aspect_ratio_ = aspect_ratio;
        update_projection();
    }

    void Camera::set_yaw(const float yaw_degrees) {
        yaw_ = yaw_degrees;
        update_camera();
    }

    void Camera::set_pitch(const float pitch_degrees) {
        pitch_ = std::clamp(pitch_degrees, -89.0f, 89.0f);
        update_camera();
    }

    void Camera::set_orientation(const float yaw_degrees, const float pitch_degrees) {
        yaw_ = yaw_degrees;
        pitch_ = std::clamp(pitch_degrees, -89.0f, 89.0f);
        update_camera();
    }

    void Camera::update_camera() {
        const float yaw_rad = glm::radians(yaw_);
        const float pitch_rad = glm::radians(pitch_);

        position_.x = target_.x + distance_ * std::cos(pitch_rad) * std::sin(yaw_rad);
        position_.y = target_.y + distance_ * std::sin(pitch_rad);
        position_.z = target_.z + distance_ * std::cos(pitch_rad) * std::cos(yaw_rad);

        view_ = glm::lookAt(position_, target_, glm::vec3(0.0f, 1.0f, 0.0f));
        view_projection_ = projection_ * view_;
    }

    void Camera::update_projection() {
        projection_ = glm::perspective(glm::radians(fov_), aspect_ratio_, near_clip_, far_clip_);
        view_projection_ = projection_ * view_;
    }
}
