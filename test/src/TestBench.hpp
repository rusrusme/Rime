//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "BufferVertexArrayTestLayer.hpp"
#include "CubeTestLayer.hpp"
#include "MaterialTestLayer.hpp"
#include "FramebufferTextureTestLayer.hpp"
#include "ModelTestLayer.hpp"
#include "RenderContextTestLayer.hpp"
#include "RenderTestLayer.hpp"
#include "ScenePipelineTestLayer.hpp"
#include "core/RimeApplication.hpp"

using namespace engine;

class TestBench : public RimeApplication {
public:
    TestBench() : RimeApplication(config::ENGINE_TITLE) {
        // push_layer(std::make_unique<RenderTestLayer>());
        // push_layer(std::make_unique<CubeTestLayer>());
        // push_layer(std::make_unique<ModelTestLayer>());
        // push_layer(std::make_unique<RenderContextTestLayer>());
        // push_layer(std::make_unique<FramebufferTextureTestLayer>());
        // push_layer(std::make_unique<BufferVertexArrayTestLayer>());
        // push_layer(std::make_unique<MaterialTestLayer>());
        push_layer(std::make_unique<ScenePipelineTestLayer>());
    }

    ~TestBench()
    override = default;

protected:
    void init(SystemContext& context) override {
    }
};
