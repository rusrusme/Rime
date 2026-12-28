//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <array>

#include "ui/ImguiLayer.hpp"
#include "UIComponent.hpp"
#include "layout/Toolbar.hpp"
#include "panel/AssetBrowser.hpp"
#include "panel/ConsolePanel.hpp"
#include "panel/DebugPanel.hpp"
#include "panel/HistoryPanel.hpp"
#include "ui/layout/DockspaceLayout.hpp"
#include "ui/layout/Titlebar.hpp"
#include "ui/panel/Hierarchy.hpp"
#include "ui/panel/Inspector.hpp"
#include "ui/panel/ViewportPanel.hpp"
#include "window/SettingsWindow.hpp"

namespace editor {
    using namespace engine;

    class UILayer : public ImguiLayer {
    public:
        void on_attach(SystemContext& context) override;
        void on_detach(SystemContext& context) override;
        void on_update(SystemContext& context, float delta_time) override;
        void on_event(SystemContext& context, Event& event) override;

    protected:
        void on_imgui_render(SystemContext& context, float delta_time) override;

    private:
        std::array<UIComponent*, 11> components_{};

        DockspaceLayout layout_;
        Titlebar titlebar_;
        Toolbar toolbar_;
        ViewportPanel viewport_;
        Hierarchy hierarchy_;
        Inspector inspector_;
        AssetBrowser asset_browser_;
        ConsolePanel console_;
        HistoryPanel history_;
        SettingsWindow settings_;
        DebugPanel debug_panel_;
    };
}
