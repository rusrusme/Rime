//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "CoreLayer.hpp"

#include "Config.hpp"
#include "EditorSettings.hpp"
#include "core/Instrumentor.hpp"
#include "core/SystemContext.hpp"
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

namespace editor {
    void CoreLayer::on_attach(SystemContext& context) {
        context.scenes.create();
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

        // Continue active drag until button is released
        if (controlling_cam_) {
            if (!is_nav_button_down) {
                controlling_cam_ = false;
                cam_controller.reset();
            }
        }
        // Only start a drag if the click began inside the viewport
        else {
            if (is_nav_button_down && viewport.hovered) {
                controlling_cam_ = true;
                cam_controller.reset();
            }
        }

        if (controlling_cam_) {
            cam_controller.on_update(cam);
        }
        else {
            cam_controller.reset();
        }

        auto scene = context.scenes.active_scene();
        if (!scene) return;

        context.scenes.on_update(dt);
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
                                      active_cam,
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

            ShortcutContext current_context = viewport.hovered || viewport.focused
                                                  ? ShortcutContext::Viewport
                                                  : Shortcuts::active_context();

            auto action = Shortcuts::find_action(e.key_code(), active_modifier, current_context);
            if (action.has_value()) {
                EventQueue::submit<EditorActionEvent>(action.value());
                return true;
            }
            return false;
        });
    }
}
