//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "Titlebar.hpp"

#include "core/RimeApplication.hpp"
#include "event/EditorEvents.hpp"
#include "event/EventQueue.hpp"
#include "scene/SceneManager.hpp"
#include "ui/Icons.hpp"
#include "util/Platform.hpp"

namespace editor {
    void Titlebar::on_init(SystemContext& context) {
    }

    void Titlebar::on_render_ui(SystemContext& context) {
        if (ImGui::BeginMainMenuBar()) {
            file_menu(context);
            edit_menu(context);
            window_menu(context);
            help_menu(context);
            ImGui::EndMainMenuBar();
        }
    }

    void Titlebar::file_menu(SystemContext& context) {
        const auto scene = context.scenes.active_scene();

        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Scene", Shortcuts::text(Action::NewScene).data())) {
                EventQueue::submit<EditorActionEvent>(Action::NewScene);
            }
            if (ImGui::MenuItem("Open Scene...", Shortcuts::text(Action::OpenScene).data())) {
                EventQueue::submit<EditorActionEvent>(Action::OpenScene);
            }
            if (ImGui::MenuItem("Save Scene", Shortcuts::text(Action::SaveScene).data())) {
                EventQueue::submit<EditorActionEvent>(Action::SaveScene);
            }
            if (ImGui::MenuItem("Save Scene As...", Shortcuts::text(Action::SaveSceneAs).data())) {
                EventQueue::submit<EditorActionEvent>(Action::SaveSceneAs);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Settings...", Shortcuts::text(Action::ToggleSettings).data())) {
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
        const auto scene = context.scenes.active_scene();

        // Todo: Edit
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", Shortcuts::text(Action::Undo).data())) {
                EventQueue::submit<EditorActionEvent>(Action::Undo);
            }
            if (ImGui::MenuItem("Redo", Shortcuts::text(Action::Redo).data())) {
                EventQueue::submit<EditorActionEvent>(Action::Redo);
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Copy", Shortcuts::text(Action::Copy).data())) {
                EventQueue::submit<EditorActionEvent>(Action::Copy);
            }
            if (ImGui::MenuItem("Paste", Shortcuts::text(Action::Paste).data())) {
                EventQueue::submit<EditorActionEvent>(Action::Paste);
            }
            ImGui::EndMenu();
        }
    }

    void Titlebar::window_menu(SystemContext& context) {
        if (ImGui::BeginMenu("Window")) {
            if (ImGui::BeginMenu("Panel")) {
                if (ImGui::MenuItem("Hierarchy", Shortcuts::text(Action::ToggleHierarchy).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleHierarchy);
                }
                if (ImGui::MenuItem("Inspector", Shortcuts::text(Action::ToggleInspector).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleInspector);
                }
                if (ImGui::MenuItem("Viewport", Shortcuts::text(Action::ToggleViewport).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleViewport);
                }
                if (ImGui::MenuItem("Asset Browser", Shortcuts::text(Action::ToggleAssetBrowser).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleAssetBrowser);
                }
                if (ImGui::MenuItem("Rime", Shortcuts::text(Action::ToggleRime).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleRime);
                }
                if (ImGui::MenuItem("Console", Shortcuts::text(Action::ToggleConsole).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleConsole);
                }
                if (ImGui::MenuItem("History", Shortcuts::text(Action::ToggleHistory).data())) {
                    EventQueue::submit<EditorActionEvent>(Action::ToggleHistory);
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Reset Layout")) {
                EventQueue::submit<EditorActionEvent>(Action::ResetLayout);
            }
            ImGui::EndMenu();
        }
    }

    void Titlebar::help_menu(SystemContext& context) {
        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("Documentation")) {
                platform::shell::open_url("https://github.com/rusrusme/BasisEngine/wiki");
            }
            ImGui::Separator();
            if (ImGui::MenuItem("About")) {
                // TODO add about window
            }
            ImGui::EndMenu();
        }
    }
}
