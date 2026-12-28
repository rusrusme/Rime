//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include "CoreLayer.hpp"
#include "EditorSettings.hpp"
#include "command/CommandHistory.hpp"
#include "command/EditorCommands.hpp"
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
            context.assets.mount("editor", EDITOR_DATA_DIRECTORY,
                                 {.generate_meta = false, .read_only = true});
            context.shaders.add_include_root(context.assets.resolve_path("editor://shaders"));

            // TODO: Replace with File -> Open Project once project management is added
            context.assets.mount("assets", EDITOR_ASSETS_DIRECTORY,
                                 {.generate_meta = true, .read_only = false});

            auto& settings = context.emplace<EditorSettings>();
            settings.register_category<CameraSettings>();
            settings.register_category<SceneSettings>();

            context.emplace<SelectionContext>();
            context.emplace<EntityClipboard>();
            context.emplace<SceneViewport>();
            context.emplace<CommandHistory>();
            context.emplace<Camera>();
            context.emplace<CameraController>();
        }
    };
}
