//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "Titlebar.hpp"

#include "command/CommandHistory.hpp"
#include "command/EditorCommands.hpp"
#include "core/RimeApplication.hpp"
#include "event/EditorEvents.hpp"
#include "event/EventQueue.hpp"
#include "scene/SceneManager.hpp"
#include "ui/panel/Hierarchy.hpp"
#include "ui/panel/ViewportPanel.hpp"
#include "util/Platform.hpp"

namespace editor {
    namespace {
        const char* shortcut_cstr(const Action action) {
            const std::string_view sv = Shortcuts::text(action);
            return sv.empty() ? nullptr : sv.data();
        }
    }

    void Titlebar::on_init(SystemContext& context) {}

    void Titlebar::on_render_ui(SystemContext& context) {
        if (ImGui::BeginMainMenuBar()) {
            file_menu(context);
            edit_menu(context);
            scene_menu(context);
            window_menu(context);
            help_menu(context);
            ImGui::EndMainMenuBar();
        }

        render_about_modal();
    }

    void Titlebar::file_menu(SystemContext& context) {
        const bool is_edit_mode = (context.scenes.scene_state() == SceneState::Edit);

        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Scene", shortcut_cstr(Action::NewScene))) {
                EventQueue::submit<EditorActionEvent>(Action::NewScene);
            }
            if (ImGui::MenuItem("Open Scene...", shortcut_cstr(Action::OpenScene))) {
                EventQueue::submit<EditorActionEvent>(Action::OpenScene);
            }

            ImGui::BeginDisabled(!is_edit_mode);
            if (ImGui::MenuItem("Save Scene", shortcut_cstr(Action::SaveScene))) {
                EventQueue::submit<EditorActionEvent>(Action::SaveScene);
            }
            if (ImGui::MenuItem("Save Scene As...", shortcut_cstr(Action::SaveSceneAs))) {
                EventQueue::submit<EditorActionEvent>(Action::SaveSceneAs);
            }
            ImGui::EndDisabled();

            ImGui::Separator();

            if (ImGui::MenuItem("Settings...", shortcut_cstr(Action::ToggleSettings))) {
                EventQueue::submit<EditorActionEvent>(Action::ToggleSettings);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Exit")) {
                EventQueue::submit<EditorActionEvent>(Action::Exit);
            }

            ImGui::EndMenu();
        }
    }

    void Titlebar::edit_menu(SystemContext& context) {
        const bool is_edit_mode = (context.scenes.scene_state() == SceneState::Edit);
        const auto& history     = context.get<CommandHistory>();
        const bool has_selected = static_cast<bool>(context.get<SelectionContext>().selected_entity);
        const bool has_clip     = context.get<EntityClipboard>().has_data();

        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", shortcut_cstr(Action::Undo), false, is_edit_mode && history.can_undo())) {
                EventQueue::submit<EditorActionEvent>(Action::Undo);
            }
            if (ImGui::MenuItem("Redo", shortcut_cstr(Action::Redo), false, is_edit_mode && history.can_redo())) {
                EventQueue::submit<EditorActionEvent>(Action::Redo);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Copy", shortcut_cstr(Action::Copy), false, has_selected)) {
                EventQueue::submit<EditorActionEvent>(Action::Copy);
            }
            if (ImGui::MenuItem("Paste", shortcut_cstr(Action::Paste), false, is_edit_mode && has_clip)) {
                EventQueue::submit<EditorActionEvent>(Action::Paste);
            }

            ImGui::EndMenu();
        }
    }

    void Titlebar::scene_menu(SystemContext& context) {
        const auto state         = context.scenes.scene_state();
        const bool is_playing    = (state == SceneState::Play);
        const bool is_simulating = (state != SceneState::Edit);
        const auto& viewport     = context.get<SceneViewport>();

        if (ImGui::BeginMenu("Scene")) {
            const char* play_label = is_playing ? "Pause" : (state == SceneState::Pause ? "Resume" : "Play");
            if (ImGui::MenuItem(play_label, shortcut_cstr(Action::TogglePlay))) {
                EventQueue::submit<EditorActionEvent>(Action::TogglePlay);
            }
            if (ImGui::MenuItem("Stop", shortcut_cstr(Action::StopPlay), false, is_simulating)) {
                EventQueue::submit<EditorActionEvent>(Action::StopPlay);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Show Grid", shortcut_cstr(Action::ToggleGrid), viewport.show_grid)) {
                EventQueue::submit<EditorActionEvent>(Action::ToggleGrid);
            }

            ImGui::EndMenu();
        }
    }

    void Titlebar::window_menu(SystemContext& context) {
        if (ImGui::BeginMenu("Window")) {
            if (ImGui::BeginMenu("Panels")) {
                for (const auto& entry : panel_entries_) {
                    const bool is_open = entry.panel ? entry.panel->visible() : false;
                    if (ImGui::MenuItem(entry.label, shortcut_cstr(entry.toggle_action), is_open)) {
                        EventQueue::submit<EditorActionEvent>(entry.toggle_action);
                    }
                }
                ImGui::EndMenu();
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Reset Layout")) {
                EventQueue::submit<EditorActionEvent>(Action::ResetLayout);
            }
            ImGui::EndMenu();
        }
    }

    void Titlebar::help_menu(SystemContext& context) {
        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("Documentation")) {
                platform::shell::open_url("https://github.com/rusrusme/Rime/wiki");
            }
            ImGui::Separator();
            if (ImGui::MenuItem("About")) {
                open_about_modal_ = true;
            }
            ImGui::EndMenu();
        }
    }

    void Titlebar::render_about_modal() {
        if (open_about_modal_) {
            ImGui::OpenPopup("About Rime");
            open_about_modal_ = false;
        }

        const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (ImGui::BeginPopupModal("About Rime", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Rime Engine & Editor");
            ImGui::Separator();
            ImGui::TextDisabled("C++20 | OpenGL 4.6 Core | EnTT | ImGui");
            ImGui::Spacing();
            if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
}
