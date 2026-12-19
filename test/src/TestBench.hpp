//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "RenderTestLayer.hpp"
#include "core/RimeApplication.hpp"

using namespace engine;

class TestBench : public RimeApplication {
public:
    TestBench() : RimeApplication(config::ENGINE_TITLE) {
        push_layer(std::make_unique<RenderTestLayer>());
    }

    ~TestBench()
    override = default;

protected:
    void init(SystemContext& context) override {
    }
};
