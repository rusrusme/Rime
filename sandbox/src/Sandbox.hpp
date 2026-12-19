//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "core/RimeApplication.hpp"

using namespace engine;

class Sandbox : public RimeApplication {
public:
    Sandbox() : RimeApplication(config::ENGINE_TITLE) {
    }

    ~Sandbox()
    override = default;

protected:
    void init(SystemContext& context) override {
    }
};
