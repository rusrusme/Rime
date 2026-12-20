//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "CubeTestLayer.hpp"
#include "ModelTestLayer.hpp"
#include "RenderTestLayer.hpp"
#include "core/RimeApplication.hpp"

using namespace engine;

class TestBench : public RimeApplication {
public:
    TestBench() : RimeApplication(config::ENGINE_TITLE) {
        push_layer(std::make_unique<RenderTestLayer>());
        push_layer(std::make_unique<CubeTestLayer>());
        push_layer(std::make_unique<ModelTestLayer>());
    }

    ~TestBench()
    override = default;

protected:
    void init(SystemContext& context) override {
    }
};
