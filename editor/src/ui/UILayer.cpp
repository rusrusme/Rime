//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "UILayer.hpp"

#include <imgui.h>
#include <ImGuizmo.h>

#include "core/RimeApplication.hpp"
#include "event/EditorEvents.hpp"
#include "event/Event.hpp"
#include "event/MouseEvents.hpp"
#include "input/Input.hpp"

namespace editor {
    void UILayer::on_attach(SystemContext& context) {
        ImguiLayer::on_attach(context);
        set_clear_backbuffer(true);

        ImGuizmo::Style& style         = ImGuizmo::GetStyle();
        style.TranslationLineThickness = 3.0f;
        style.TranslationLineArrowSize = 5.0f;
        style.CenterCircleSize         = 4.0f;
        style.HatchedAxisLineThickness = 0.0f;

        components_ = {
            &layout_,
            &titlebar_,
            &viewport_,
            &hierarchy_,
            &inspector_,
            &asset_browser_,
            &console_
        };

        titlebar_.set_panel_entries({
            {"Hierarchy",     Action::ToggleHierarchy,    &hierarchy_},
            {"Inspector",     Action::ToggleInspector,    &inspector_},
            {"Viewport",      Action::ToggleViewport,     &viewport_},
            {"Asset Browser", Action::ToggleAssetBrowser, &asset_browser_},
            {"Console",       Action::ToggleConsole,      &console_},
        });

        for (auto* component : components_) {
            component->on_init(context);
            component->load_config();
        }
    }

    void UILayer::on_detach(SystemContext& context) {
        for (auto* component : components_) {
            component->save_config();
        }
        ImguiLayer::on_detach(context);
    }

    void UILayer::on_update(SystemContext& context, float delta_time) {
        for (auto* component : components_) {
            component->on_update(context, delta_time);
        }
    }

    void UILayer::on_event(SystemContext& context, Event& event) {
        ImguiLayer::on_event(context, event);
        if (event.handled) return;

        EventDispatcher dispatcher(event);
        dispatcher.dispatch<EditorActionEvent>([&](const EditorActionEvent& action) {
            switch (action.action()) {
                case Action::GizmoSelect:
                    viewport_.gizmo().set_enabled(false);
                    return true;
                case Action::GizmoTranslate:
                    viewport_.gizmo().set_operation(ImGuizmo::TRANSLATE);
                    return true;
                case Action::GizmoRotate:
                    viewport_.gizmo().set_operation(ImGuizmo::ROTATE);
                    return true;
                case Action::GizmoScale:
                    viewport_.gizmo().set_operation(ImGuizmo::SCALE);
                    return true;

                case Action::ToggleGrid: {
                    auto& viewport     = context.get<SceneViewport>();
                    viewport.show_grid = !viewport.show_grid;
                    return true;
                }
                case Action::ResetLayout: {
                    layout_.reset_layout();
                    return true;
                }
                // case Action::ToggleDebug :
                //     debug_panel_.toggle_visible();
                //     return true;
                case Action::ToggleConsole:
                    console_.toggle_visible();
                    return true;
                case Action::ToggleInspector:
                    inspector_.toggle_visible();
                    return true;
                case Action::ToggleHierarchy:
                    hierarchy_.toggle_visible();
                    return true;
                case Action::ToggleViewport:
                    viewport_.toggle_visible();
                    return true;
                case Action::ToggleAssetBrowser:
                    asset_browser_.toggle_visible();
                    return true;
                // case Action::ToggleHistory :
                //     history_panel_.toggle_visible();
                //     return true;
                // case Action::ToggleSettings :
                //     settings_window_.toggle_visible();
                //     return true;
                case Action::CreateEntity: {
                    hierarchy_.create_entity();
                    return true;
                }
                case Action::DeleteEntity: {
                    hierarchy_.delete_entity(context);
                    return true;
                }
                case Action::RenameEntity: {
                    hierarchy_.rename_entity(context);
                    return true;
                }
                case Action::DuplicateEntity: {
                    hierarchy_.duplicate_entity(context);
                    return true;
                }
                case Action::DeselectEntity: {
                    if (viewport_.gizmo().is_using()) {
                        viewport_.gizmo().cancel_drag(context);
                    }
                    else {
                        context.get<SelectionContext>().clear();
                    }
                    return true;
                }
                case Action::Exit:
                    RimeApplication::get().close();
                    return true;
                default: break;
            }
            return false;
        });
    }

    void UILayer::on_imgui_render(SystemContext& context, float delta_time) {
        ImGuizmo::BeginFrame();

        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) {
            Shortcuts::set_active_context(ShortcutContext::Global);
        }

        layout_.on_render_ui(context);
        titlebar_.on_render_ui(context);

        // debug_panel_.on_render_ui(context);
        // settings_window_.on_render_ui(context);

        // toolbar_.on_render_ui(context);
        hierarchy_.on_render_ui(context);
        inspector_.on_render_ui(context);
        asset_browser_.on_render_ui(context);
        console_.on_render_ui(context);

        viewport_.on_render_ui(context);

        // history_panel_.on_render_ui(context);
    }
}
