//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "core/Timestep.hpp"

#include "WindowSystem.hpp"

namespace engine {
    float Clock::update() {
        const double now      = current_time();
        const auto delta_time = static_cast<float>(now - last_frame_time_);
        last_frame_time_      = now;
        return delta_time;
    }

    double Clock::current_time() {
        return window::time();
    }
}