//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include "CoreLayer.hpp"
#include "EditorSettings.hpp"
#include "command/CommandHistory.hpp"
#include "core/RimeApplication.hpp"
#include "ui/UILayer.hpp"
#include "render/Camera.hpp"
#include "render/CameraController.hpp"
#include "ui/panel/ViewportPanel.hpp"

namespace editor {
    using namespace engine;

    class EditorApp : public RimeApplication {
    public:
        EditorApp() : RimeApplication(config::ENGINE_TITLE) {
            push_layer(std::make_unique<CoreLayer>());
            push_overlay(std::make_unique<UILayer>());
        }

        ~EditorApp() override = default;

    protected:
        void init(SystemContext& context) override {
            auto& settings = context.emplace<EditorSettings>();

            context.emplace<SelectionContext>();
            context.emplace<SceneViewport>();
            context.emplace<CommandHistory>();
            context.emplace<SceneViewport>();
            context.emplace<Camera>();
            context.emplace<CameraController>();
        }
    };
}
