//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <vector>

#include "event/EditorActions.hpp"
#include "ui/UIComponent.hpp"

namespace editor {
    struct PanelMenuEntry {
        const char* label;
        Action toggle_action;
        const UIComponent* panel;
    };

    class Titlebar : public UIComponent {
    public:
        Titlebar() : UIComponent("Titlebar") {}
        ~Titlebar() override = default;

        void on_init(SystemContext& context) override;
        void on_render_ui(SystemContext& context) override;

        void set_panel_entries(std::vector<PanelMenuEntry> entries) { panel_entries_ = std::move(entries); }

    private:
        void file_menu(SystemContext& context);
        void edit_menu(SystemContext& context);
        void scene_menu(SystemContext& context);
        void window_menu(SystemContext& context);
        void help_menu(SystemContext& context);
        void render_about_modal();

        std::vector<PanelMenuEntry> panel_entries_;
        bool open_about_modal_{false};
    };
}
