//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "CoreLayer.hpp"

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
#include "render/MaterialSerializer.hpp"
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

    static void populate_pipeline_test_scene(Scene& scene, SystemContext& context) {
        const AssetHandle sphere_handle = context.assets.handle("primitive://sphere");
        const AssetHandle cube_handle   = context.assets.handle("primitive://cube");
        const AssetHandle plane_handle  = context.assets.handle("primitive://plane");

        auto save_mat = [&](const std::string& filename, const Material& mat) -> AssetHandle {
            const std::string v_path = "assets://materials/" + filename + ".mat";
            const auto disk_path     = context.assets.resolve_path(v_path);
            MaterialSerializer::save(disk_path, mat, context.assets);
            return context.assets.register_file(v_path, true);
        };

        // 0. Main Camera (needed for Play mode!)
        {
            auto cam    = scene.create_entity("Main Camera");
            auto& tf    = cam.get_component<TransformComponent>();
            tf.position = {0.0f, 2.5f, 12.0f};
            tf.rotation = {-10.0f, 0.0f, 0.0f};
            cam.add_component<CameraComponent>(45.0f, 0.1f, 100.0f, true);
        }

        // Materials (saved as .mat assets so .scene reloads identically)
        const AssetHandle floor_mat = save_mat("GlossyFloor", Material{
                                                   .name              = "GlossyFloor",
                                                   .base_color_factor = {0.14f, 0.16f, 0.20f, 1.0f},
                                                   .metallic_factor   = 0.25f,
                                                   .roughness_factor  = 0.24f
                                               });
        const AssetHandle dark_metal_mat = save_mat("BrushedSteel", Material{
                                                        .name              = "BrushedSteel",
                                                        .base_color_factor = {0.82f, 0.85f, 0.90f, 1.0f},
                                                        .metallic_factor   = 0.95f,
                                                        .roughness_factor  = 0.22f
                                                    });
        const AssetHandle satin_ceramic_mat = save_mat("SatinCeramic", Material{
                                                           .name              = "SatinCeramic",
                                                           .base_color_factor = {0.88f, 0.86f, 0.82f, 1.0f},
                                                           .metallic_factor   = 0.05f,
                                                           .roughness_factor  = 0.42f
                                                       });
        const AssetHandle offscreen_mat = save_mat("OffscreenCluster", Material{
                                                       .name              = "OffscreenCluster",
                                                       .base_color_factor = {0.95f, 0.55f, 0.15f, 1.0f},
                                                       .metallic_factor   = 0.15f,
                                                       .roughness_factor  = 0.55f
                                                   });

        // 1. Directional Light
        {
            auto e      = scene.create_entity("Directional Light");
            auto& tf    = e.get_component<TransformComponent>();
            tf.rotation = {-55.0f, 40.0f, 0.0f};
            e.add_component<DirectionalLightComponent>(glm::vec3{0.75f, 0.82f, 1.00f}, 0.55f);
        }

        // 2. 3 Orbiting Point Lights + Emissive Marker Spheres
        const std::array<glm::vec3, 3> light_colors = {
            {
                {1.00f, 0.25f, 0.15f},
                {0.15f, 1.00f, 0.38f},
                {0.20f, 0.55f, 1.00f},
            }
        };
        for (size_t i = 0; i < 3; ++i) {
            const float phase     = static_cast<float>(i) * (glm::two_pi<float>() / 3.0f);
            const float bob_phase = static_cast<float>(i) * 2.1f;
            const float y         = 0.85f + 0.45f * std::sin(bob_phase);

            const AssetHandle bulb_mat = save_mat("LightMarker_" + std::to_string(i), Material{
                                                      .name              = "LightMarker_" + std::to_string(i),
                                                      .base_color_factor = {0.02f, 0.02f, 0.02f, 1.0f},
                                                      .emissive_factor   = light_colors[i] * 2.2f,
                                                      .metallic_factor   = 0.0f,
                                                      .roughness_factor  = 1.0f
                                                  });

            auto e      = scene.create_entity("PointLight_" + std::to_string(i));
            auto& tf    = e.get_component<TransformComponent>();
            tf.position = {std::cos(phase) * 3.8f, y, std::sin(phase) * 3.8f};
            tf.scale    = glm::vec3(0.24f);

            e.add_component<PointLightComponent>(light_colors[i], 18.0f, 11.0f);
            e.add_component<MeshComponent>(sphere_handle);
            e.add_component<MaterialComponent>(bulb_mat);
            e.add_component<OrbitComponent>(OrbitComponent{
                .center        = {0.0f, 0.85f, 0.0f},
                .radius        = 3.8f,
                .speed         = 0.75f,
                .phase         = phase,
                .bob_amplitude = 0.45f,
                .bob_speed     = 1.6f,
                .bob_phase     = bob_phase
            });
        }

        // 3. Floor Plane
        {
            auto e      = scene.create_entity("Floor");
            auto& tf    = e.get_component<TransformComponent>();
            tf.position = {0.0f, -1.5f, 0.0f};
            tf.scale    = {16.0f, 1.0f, 16.0f};
            e.add_component<MeshComponent>(plane_handle);
            e.add_component<MaterialComponent>(floor_mat);
        }

        // 4. 16 Interleaved Opaque Objects
        for (uint32_t i = 0; i < 16; ++i) {
            const float angle  = (static_cast<float>(i) / 16.0f) * glm::two_pi<float>();
            const float rad    = (i % 2 == 0) ? 4.4f : 3.2f;
            const bool is_even = (i % 2 == 0);

            auto e      = scene.create_entity((is_even ? "Sphere_" : "Cube_") + std::to_string(i));
            auto& tf    = e.get_component<TransformComponent>();
            tf.position = {std::cos(angle) * rad, -0.85f, std::sin(angle) * rad};
            tf.rotation = {0.0f, glm::degrees(-angle), 0.0f};
            tf.scale    = glm::vec3(0.95f);

            e.add_component<MeshComponent>(is_even ? sphere_handle : cube_handle);
            e.add_component<MaterialComponent>(is_even ? dark_metal_mat : satin_ceramic_mat);
        }

        // 5. 12 Offscreen Cubes
        for (uint32_t i = 0; i < 12; ++i) {
            auto e      = scene.create_entity("OffscreenCube_" + std::to_string(i));
            auto& tf    = e.get_component<TransformComponent>();
            tf.position = {-5.5f + static_cast<float>(i) * 1.0f, 0.0f, 35.0f};
            tf.scale    = glm::vec3(0.75f);
            e.add_component<MeshComponent>(cube_handle);
            e.add_component<MaterialComponent>(offscreen_mat);
        }

        // 6. 3 Overlapping Translucent Glass Panes
        struct GlassSpec {
            const char* name;
            glm::vec3 pos;
            glm::vec4 color;
        };
        const std::array<GlassSpec, 3> panes = {
            {
                {"BlueGlass", {0.55f, 0.25f, 1.25f}, {0.20f, 0.52f, 0.98f, 0.45f}},
                {"RedGlass", {-0.55f, 0.25f, -1.25f}, {0.95f, 0.18f, 0.22f, 0.45f}},
                {"GreenGlass", {0.00f, 0.25f, 0.00f}, {0.18f, 0.92f, 0.42f, 0.45f}},
            }
        };
        for (const auto& pane : panes) {
            const AssetHandle glass_mat = save_mat(pane.name, Material{
                                                       .name              = pane.name,
                                                       .base_color_factor = pane.color,
                                                       .metallic_factor   = 0.1f,
                                                       .roughness_factor  = 0.15f,
                                                       .alpha_mode        = AlphaMode::Blend,
                                                       .double_sided      = true
                                                   });

            auto e      = scene.create_entity(pane.name);
            auto& tf    = e.get_component<TransformComponent>();
            tf.position = pane.pos;
            tf.rotation = {90.0f, 0.0f, 0.0f};
            tf.scale    = {2.1f, 1.0f, 2.2f};
            e.add_component<MeshComponent>(plane_handle);
            e.add_component<MaterialComponent>(glass_mat);
        }
    }

    void CoreLayer::on_attach(SystemContext& context) {
        context.scenes.create();
        populate_pipeline_test_scene(*context.scenes.active_scene(), context);
        config::load();
        context.get<EditorSettings>().load_all();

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
        const Camera* active_cam = is_edit_mode ? &cam : nullptr;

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
        const std::string name = scene ? scene->name() : SceneManager::DEFAULT_SCENE;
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
