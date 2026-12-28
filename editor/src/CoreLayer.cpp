//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "CoreLayer.hpp"

#include <ranges>

#include "Config.hpp"
#include "EditorSettings.hpp"
#include "asset/AssetManager.hpp"
#include "command/CommandHistory.hpp"
#include "command/EditorCommands.hpp"
#include "command/Transaction.hpp"
#include "core/Instrumentor.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "event/EditorEvents.hpp"
#include "event/EventQueue.hpp"
#include "event/KeyEvents.hpp"
#include "event/Shortcuts.hpp"
#include "input/Input.hpp"
#include "input/MouseCodes.hpp"
#include "scene/SceneManager.hpp"
#include "render/Camera.hpp"
#include "render/CameraController.hpp"
#include "render/SceneRenderer.hpp"
#include "ui/panel/ViewportPanel.hpp"
#include "util/Platform.hpp"

namespace editor {
    void CameraSettings::on_render_ui(SystemContext& context) {
        auto& cam_controller = context.get<CameraController>();
        ImGui::Spacing();
        if (ImGui::SliderFloat("Orbit Speed", &orbit_speed, 0.1f, 1.0f, "%.1f")) {
            cam_controller.set_orbit_speed(orbit_speed);
        }
        if (ImGui::SliderFloat("Pan Speed", &pan_speed, 0.1f, 1.0f, "%.1f")) {
            cam_controller.set_pan_speed(pan_speed);
        }
        if (ImGui::SliderFloat("Zoom Speed", &zoom_speed, 0.1f, 1.0f, "%.1f")) {
            cam_controller.set_zoom_speed(zoom_speed);
        }
    }

    void CameraSettings::load() {
        orbit_speed = config::get_value("CameraController_orbit_speed", orbit_speed);
        pan_speed   = config::get_value("CameraController_pan_speed", pan_speed);
        zoom_speed  = config::get_value("CameraController_zoom_speed", zoom_speed);
    }

    void CameraSettings::save() {
        config::set_value("CameraController_orbit_speed", orbit_speed);
        config::set_value("CameraController_pan_speed", pan_speed);
        config::set_value("CameraController_zoom_speed", zoom_speed);
    }

    void SceneSettings::on_render_ui(SystemContext& context) {
        ImGui::Spacing();
        ImGui::Checkbox("Load Startup Scene", &load_startup_scene);

        ImGui::BeginDisabled(!load_startup_scene);
        if (const char* preview = startup_scene.empty()
                                      ? "None"
                                      : startup_scene.c_str(); ImGui::BeginCombo("Startup Scene", preview)) {
            for (const auto& meta : context.assets.registry() | std::views::values) {
                if (meta.type != Asset::SCENE) continue;

                const bool is_selected = (startup_scene == meta.virtual_path);
                if (ImGui::Selectable(meta.virtual_path.c_str(), is_selected)) {
                    startup_scene = meta.virtual_path;
                }
                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
    }

    void SceneSettings::load() {
        load_startup_scene = config::get_value("Scene_load_startup_scene", load_startup_scene);
        startup_scene      = config::get_value("Scene_startup_scene", startup_scene);
    }

    void SceneSettings::save() {
        config::set_value("Scene_load_startup_scene", load_startup_scene);
        config::set_value("Scene_startup_scene", startup_scene);
    }

    void CoreLayer::on_attach(SystemContext& context) {
        config::load();

        auto& settings       = context.get<EditorSettings>();
        auto& scene_settings = settings.get<SceneSettings>();
        settings.load_all();

        const auto& cam_settings = settings.get<CameraSettings>();
        auto& cam_controller     = context.get<CameraController>();
        cam_controller.set_orbit_speed(cam_settings.orbit_speed);
        cam_controller.set_pan_speed(cam_settings.pan_speed);
        cam_controller.set_zoom_speed(cam_settings.zoom_speed);

        if (scene_settings.load_startup_scene &&
            !scene_settings.startup_scene.empty() &&
            context.scenes.load(scene_settings.startup_scene, context)) {
            if (scene_settings.startup_scene.starts_with("editor://")) {
                if (auto scene = context.scenes.active_scene()) {
                    scene->set_path("");
                    scene->set_name(SceneManager::UNTITLED_SCENE);
                }
            }
        }
        else {
            context.scenes.create();
        }

        msaa_fb_ = std::make_unique<Framebuffer>(FramebufferSpec{
            .width       = 1280,
            .height      = 720,
            .samples     = 4,
            .attachments = {TextureFormat::RGBA8, TextureFormat::Depth24Stencil8}
        });
        resolve_fb_ = std::make_unique<Framebuffer>(FramebufferSpec{
            .width       = 1280,
            .height      = 720,
            .samples     = 1,
            .attachments = {TextureFormat::RGBA8}
        });

        context.get<SceneViewport>().framebuffer = resolve_fb_.get();

        auto& cam = context.get<Camera>();
        cam.set_viewport_size(1280, 720);

        grid_.init(context);

        // Keybindings
        Shortcuts::bind(Action::NewScene, "Ctrl+N", Key::N, Ctrl);
        Shortcuts::bind(Action::OpenScene, "Ctrl+O", Key::O, Ctrl);
        Shortcuts::bind(Action::SaveScene, "Ctrl+S", Key::S, Ctrl);
        Shortcuts::bind(Action::SaveSceneAs,
                        "Ctrl+Shift+S",
                        Key::S, Ctrl | Shift);
        Shortcuts::bind(Action::Undo, "Ctrl+Z", Key::Z, Ctrl);
        Shortcuts::bind(Action::Redo, "Ctrl+Y", Key::Y, Ctrl);
        Shortcuts::bind(Action::Copy, "Ctrl+C", Key::C, Ctrl);
        Shortcuts::bind(Action::Paste, "Ctrl+V", Key::V, Ctrl);
        Shortcuts::bind(Action::DuplicateEntity, "Ctrl+D",
                        Key::D, Ctrl, ShortcutContext::Hierarchy);
        Shortcuts::bind(Action::DeleteEntity, "Delete",
                        Key::DELETE, None, ShortcutContext::Hierarchy);
        Shortcuts::bind(Action::RenameEntity, "F2",
                        Key::F2, None, ShortcutContext::Hierarchy);
        Shortcuts::bind(Action::DeselectEntity, "Escape",
                        Key::ESCAPE, None, ShortcutContext::Hierarchy);
        Shortcuts::bind(Action::DeselectEntity, "Escape",
                        Key::ESCAPE, None, ShortcutContext::Viewport);
        Shortcuts::bind(Action::TogglePlay, "Space", Key::SPACE);
        Shortcuts::bind(Action::StopPlay, "Shift+Space", Key::SPACE, Shift);
        Shortcuts::bind(Action::GizmoSelect, "Q", Key::Q, None, ShortcutContext::Viewport);
        Shortcuts::bind(Action::GizmoTranslate, "W", Key::W, None, ShortcutContext::Viewport);
        Shortcuts::bind(Action::GizmoRotate, "E", Key::E, None, ShortcutContext::Viewport);
        Shortcuts::bind(Action::GizmoScale, "R", Key::R, None, ShortcutContext::Viewport);
        Shortcuts::bind(Action::ToggleHierarchy, "Alt+1", Key::NUM_1, Alt);
        Shortcuts::bind(Action::ToggleInspector, "Alt+2", Key::NUM_2, Alt);
        Shortcuts::bind(Action::ToggleViewport, "Alt+3", Key::NUM_3, Alt);
        Shortcuts::bind(Action::ToggleAssetBrowser, "Alt+4", Key::NUM_4, Alt);
        Shortcuts::bind(Action::ToggleConsole, "Alt+6", Key::NUM_6, Alt);
        Shortcuts::bind(Action::ToggleConsole, // Alternative binding
                        "Ctrl+Shift+`",
                        Key::GRAVE_ACCENT, Ctrl | Shift);
        Shortcuts::bind(Action::ToggleHistory, "Alt+7", Key::NUM_7, Alt);
        Shortcuts::bind(Action::ToggleSettings, "Ctrl+,", Key::COMMA, Ctrl);
        Shortcuts::bind(Action::ToggleDebug, "F3", Key::F3);
        Shortcuts::bind(Action::ToggleGrid, "G", Key::G, None, ShortcutContext::Viewport);
    }

    void CoreLayer::on_detach(SystemContext& context) {
        context.get<SceneViewport>().framebuffer = nullptr;
        resolve_fb_.reset();
        msaa_fb_.reset();

        context.get<EditorSettings>().save_all();
        config::save();
    }

    void CoreLayer::on_update(SystemContext& context, float dt) {
        PROFILE_FUNCTION();

        auto& cam            = context.get<Camera>();
        auto& cam_controller = context.get<CameraController>();
        const auto& viewport = context.get<SceneViewport>();

        const bool rmb                = Input::mouse_button_pressed(Mouse::MOUSE_BUTTON_RIGHT);
        const bool mmb                = Input::mouse_button_pressed(Mouse::MOUSE_BUTTON_MIDDLE);
        const bool is_nav_button_down = rmb || mmb;

        if (controlling_cam_) {
            if (!is_nav_button_down) {
                controlling_cam_ = false;
                cam_controller.reset();
            }
        }
        else if (is_nav_button_down && viewport.hovered) {
            controlling_cam_ = true;
            cam_controller.reset();
        }

        if (controlling_cam_) {
            cam_controller.on_update(cam);
        }
        else {
            cam_controller.reset();
        }

        if (context.scenes.active_scene()) {
            context.scenes.on_update(dt);
        }

        sync_window_title(context);
    }

    void CoreLayer::on_render(SystemContext& context, float dt) {
        PROFILE_FUNCTION();

        auto& cam            = context.get<Camera>();
        const auto& viewport = context.get<SceneViewport>();

        const auto width  = static_cast<uint32_t>(viewport.size.x);
        const auto height = static_cast<uint32_t>(viewport.size.y);

        if (width > 0 && height > 0 &&
            (width != msaa_fb_->width() || height != msaa_fb_->height())) {
            msaa_fb_->resize(width, height);
            resolve_fb_->resize(width, height);
            cam.set_viewport_size(width, height);
        }

        const bool is_edit_mode  = context.scenes.scene_state() == SceneState::Edit;
        const Camera* _ /*active_cam*/ = is_edit_mode ? &cam : nullptr;

        context.renderer.render_scene(
            context.scenes.active_scene(),
            context,
            dt,
            // TODO: If camera exists in ECS use it otherwise the editor camera: &cam
            /* active_cam, */ &cam,
            msaa_fb_.get()
        );

        if (is_edit_mode && viewport.show_grid) {
            grid_.render(context, cam, msaa_fb_.get());
        }

        msaa_fb_->blit_to(*resolve_fb_, ClearFlags::Color);
    }

    void CoreLayer::on_event(SystemContext& context, Event& event) {
        PROFILE_FUNCTION();

        auto& cam            = context.get<Camera>();
        auto& cam_controller = context.get<CameraController>();
        auto& viewport       = context.get<SceneViewport>();

        EventDispatcher dispatcher(event);

        dispatcher.dispatch<EditorActionEvent>([&](const EditorActionEvent& e) {
            return handle_action(context, e.action());
        });
        if (event.handled) return;

        dispatcher.dispatch<MouseScrolledEvent>([&](const MouseScrolledEvent& e) {
            if (!viewport.hovered) return false;
            cam_controller.on_event(cam, event);
            return true;
        });
        if (event.handled) return;

        context.scenes.on_event(event);
        if (event.handled) return;

        dispatcher.dispatch<KeyPressedEvent>([&](const KeyPressedEvent& e) {
            KeyModifier active_modifier = None;
            if (Input::key_pressed(Key::LEFT_CONTROL) || Input::key_pressed(Key::RIGHT_CONTROL)) {
                active_modifier |= Ctrl;
            }
            if (Input::key_pressed(Key::LEFT_SHIFT) || Input::key_pressed(Key::RIGHT_SHIFT)) {
                active_modifier |= Shift;
            }
            if (Input::key_pressed(Key::LEFT_ALT) || Input::key_pressed(Key::RIGHT_ALT)) {
                active_modifier |= Alt;
            }

            const ShortcutContext current_context = viewport.hovered || viewport.focused
                                                        ? ShortcutContext::Viewport
                                                        : Shortcuts::active_context();

            if (const auto action = Shortcuts::find_action(e.key_code(), active_modifier, current_context)) {
                EventQueue::submit<EditorActionEvent>(*action);
                return true;
            }
            return false;
        });
    }

    bool CoreLayer::handle_action(SystemContext& context, const Action action) {
        const bool is_edit_mode = (context.scenes.scene_state() == SceneState::Edit);

        switch (action) {
            case Action::NewScene:
                new_scene(context);
                return true;
            case Action::OpenScene:
                open_scene(context);
                return true;
            case Action::SaveScene:
                if (is_edit_mode) save_scene(context);
                return true;
            case Action::SaveSceneAs:
                if (is_edit_mode) save_scene_as(context);
                return true;

            case Action::Undo:
                if (is_edit_mode) {
                    context.get<CommandHistory>().undo(context);
                }
                return true;
            case Action::Redo:
                if (is_edit_mode) {
                    context.get<CommandHistory>().redo(context);
                }
                return true;
            case Action::Copy:
                copy_selected_entity(context);
                return true;
            case Action::Paste:
                if (is_edit_mode) paste_entity(context);
                return true;

            case Action::TogglePlay:
                toggle_play(context);
                return true;
            case Action::StopPlay:
                stop_play(context);
                return true;

            default:
                return false;
        }
    }

    void CoreLayer::new_scene(SystemContext& context) {
        stop_play(context);
        context.get<SelectionContext>().clear();
        context.get<CommandHistory>().clear();
        context.scenes.create();
        CLIENT_INFO("Created new scene");
    }

    void CoreLayer::open_scene(SystemContext& context) {
        const std::string filepath = platform::file::open_file(platform::file_dialog::SCENE);
        if (filepath.empty()) return;

        stop_play(context);
        if (!context.scenes.load(filepath, context)) {
            CLIENT_ERROR("Failed to open scene: '{}'", filepath);
            return;
        }

        if (const auto scene = context.scenes.active_scene()) {
            scene->set_path(filepath);
            scene->set_name(std::filesystem::path(filepath).stem().string());
        }

        context.get<SelectionContext>().clear();
        context.get<CommandHistory>().clear();
        CLIENT_INFO("Opened scene: '{}'", filepath);
    }

    void CoreLayer::save_scene(SystemContext& context) {
        const auto scene = context.scenes.active_scene();
        if (!scene) return;

        if (scene->path().empty()) {
            save_scene_as(context);
            return;
        }

        context.scenes.save(scene->path(), context);
        context.get<CommandHistory>().set_clean();
        CLIENT_INFO("Saved scene: '{}'", scene->path());
    }

    void CoreLayer::save_scene_as(SystemContext& context) {
        const auto scene = context.scenes.active_scene();
        if (!scene) return;

        const std::string filepath = platform::file::save_file(platform::file_dialog::SCENE, "scene");
        if (filepath.empty()) return;

        scene->set_path(filepath);
        scene->set_name(std::filesystem::path(filepath).stem().string());
        context.scenes.save(filepath, context);
        context.get<CommandHistory>().set_clean();
        CLIENT_INFO("Saved scene as: '{}'", filepath);
    }

    void CoreLayer::copy_selected_entity(SystemContext& context) {
        Entity selected = context.get<SelectionContext>().selected_entity;
        if (!selected) return;

        context.get<EntityClipboard>().snapshot = EntitySnapshot::serialize(selected, context);
        CLIENT_TRACE("Copied entity [{}]", static_cast<uint64_t>(selected.uuid()));
    }

    void CoreLayer::paste_entity(SystemContext& context) {
        const auto& clipboard = context.get<EntityClipboard>();
        if (!clipboard.has_data() || !context.scenes.active_scene()) return;

        nlohmann::json pasted = clipboard.snapshot;
        const UUID new_uuid{};
        pasted["id"]    = static_cast<uint64_t>(new_uuid);
        pasted["label"] = pasted.value("label", std::string("Entity")) + " (Copy)";

        auto& history = context.get<CommandHistory>();
        Transaction tx("Paste Entity", history);
        history.record(std::make_unique<CreateEntityCommand>(std::move(pasted)), context);

        auto& selection           = context.get<SelectionContext>();
        selection.selected_entity = {};
        selection.selected_uuid   = new_uuid;
    }

    void CoreLayer::toggle_play(SystemContext& context) {
        auto& selection = context.get<SelectionContext>();

        switch (context.scenes.scene_state()) {
            case SceneState::Edit:
                selection.selected_entity = {}; // Re-resolved by UUID on simulation scene next frame
                context.scenes.on_play();
                CLIENT_INFO("Entered Play mode");
                break;
            case SceneState::Play:
                context.scenes.on_pause();
                CLIENT_INFO("Paused Play mode");
                break;
            case SceneState::Pause:
                context.scenes.on_play();
                CLIENT_INFO("Resumed Play mode");
                break;
        }
    }

    void CoreLayer::stop_play(SystemContext& context) {
        if (context.scenes.scene_state() == SceneState::Edit) return;

        context.get<SelectionContext>().selected_entity = {};
        context.scenes.on_stop();
        CLIENT_INFO("Stopped Play mode");
    }

    void CoreLayer::sync_window_title(SystemContext& context) {
        const auto scene       = context.scenes.active_scene();
        const std::string name = scene ? scene->name() : SceneManager::UNTITLED_SCENE;
        const bool dirty       = context.get<CommandHistory>().dirty();
        const auto state       = context.scenes.scene_state();

        std::string title = std::string(engine::config::ENGINE_TITLE) + " - " + name;
        if (dirty) {
            title += '*';
        }
        if (state == SceneState::Play) {
            title += " [PLAY]";
        }
        else if (state == SceneState::Pause) {
            title += " [PAUSED]";
        }

        if (title != last_window_title_) {
            last_window_title_ = title;
            context.window.set_title(last_window_title_);
        }
    }
}
