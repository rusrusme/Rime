//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include "scene/Scene.hpp"

namespace engine {
    class OrbitSystem {
    public:
        static void on_update(Scene& scene, const float dt) {
            const auto view = scene.view<TransformComponent, OrbitComponent>(exclude<DisabledComponent>);
            for (const auto& [entity, transform, orbit] : view.each()) {
                orbit.elapsed      += dt;
                const float angle  = orbit.elapsed * orbit.speed + orbit.phase;
                const float y      = orbit.center.y + orbit.bob_amplitude * std::sin(orbit.elapsed * orbit.bob_speed + orbit.bob_phase);
                transform.position = {
                    orbit.center.x + std::cos(angle) * orbit.radius,
                    y,
                    orbit.center.z + std::sin(angle) * orbit.radius
                };
            }
        }
    };
}
