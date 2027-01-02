//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include "BufferVertexArrayTestLayer.hpp"
#include "MaterialTestLayer.hpp"
#include "FramebufferTextureTestLayer.hpp"
#include "PipelineAssetTestLayer.hpp"
#include "PointShadowTestLayer.hpp"
#include "RenderContextTestLayer.hpp"
#include "RenderTestLayer.hpp"
#include "ScenePipelineTestLayer.hpp"
#include "ShadowTestLayer.hpp"
#include "SkyTestLayer.hpp"
#include "core/RimeApplication.hpp"

using namespace engine;

class TestBench : public RimeApplication {
public:
    TestBench() : RimeApplication(config::ENGINE_TITLE) {
        // push_layer(std::make_unique<RenderTestLayer>());
        // push_layer(std::make_unique<RenderContextTestLayer>());
        // push_layer(std::make_unique<FramebufferTextureTestLayer>());
        // push_layer(std::make_unique<BufferVertexArrayTestLayer>());
        // push_layer(std::make_unique<MaterialTestLayer>());
        // push_layer(std::make_unique<PipelineAssetTestLayer>());
        // push_layer(std::make_unique<ScenePipelineTestLayer>());
        // push_layer(std::make_unique<SkyTestLayer>());
        // push_layer(std::make_unique<ShadowTestLayer>());
        push_layer(std::make_unique<PointShadowTestLayer>());
    }

    ~TestBench()
    override = default;

protected:
    void init(SystemContext& context) override {}
};
