//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <memory>
#include <string>

#include "EditorSettings.hpp"
#include "core/Layer.hpp"
#include "event/EditorActions.hpp"
#include "render/Framebuffer.hpp"
#include "scene/ViewportGrid.hpp"

namespace editor {
    using namespace engine;

    class CameraSettings : public SettingsCategory {
    public:
        ~CameraSettings() override = default;

        float orbit_speed{0.5f};
        float pan_speed{0.5f};
        float zoom_speed{0.5f};

        [[nodiscard]] std::string_view name() const override { return "Camera"; }

        void on_render_ui(SystemContext& context) override;

        void load() override;
        void save() override;
    };

    class SceneSettings : public SettingsCategory {
    public:
        ~SceneSettings() override = default;

        bool load_startup_scene{true};
        std::string startup_scene{"editor://scenes/startup.scene"};

        [[nodiscard]] std::string_view name() const override { return "Scene"; }

        void on_render_ui(SystemContext& context) override;

        void load() override;
        void save() override;
    };

    class CoreLayer : public Layer {
    public:
        void on_attach(SystemContext& context) override;
        void on_detach(SystemContext& context) override;

        void on_update(SystemContext& context, float dt) override;
        void on_render(SystemContext& context, float dt) override;
        void on_event(SystemContext& context, Event& event) override;

    private:
        bool handle_action(SystemContext& context, Action action);
        void new_scene(SystemContext& context);
        void open_scene(SystemContext& context);
        void save_scene(SystemContext& context);
        void save_scene_as(SystemContext& context);
        void copy_selected_entity(SystemContext& context);
        void paste_entity(SystemContext& context);
        void toggle_play(SystemContext& context);
        void stop_play(SystemContext& context);
        void sync_window_title(SystemContext& context);

        bool controlling_cam_ = false;
        std::string last_window_title_;

        std::unique_ptr<Framebuffer> msaa_fb_{nullptr};
        std::unique_ptr<Framebuffer> resolve_fb_{nullptr};

        ViewportGrid grid_;
    };
}
