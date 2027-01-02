//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Camera.hpp"
#include "render/CameraController.hpp"
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/SceneRenderer.hpp"
#include "render/ShaderData.hpp"

using namespace engine;

class ScenePipelineTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        const float aspect = context.window.height() > 0
                             ? static_cast<float>(context.window.width()) / static_cast<float>(context.window.height())
                             : 16.0f / 9.0f;
        camera_ = Camera(45.0f, aspect, 0.1f, 100.0f);
        camera_.set_target({0.0f, 0.0f, 0.0f});
        camera_.set_distance(12.0f);

        // Configure custom clear color & enable frustum culling
        context.renderer.set_settings(SceneRenderSettings{
            .clear_color     = {0.04f, 0.05f, 0.07f, 1.0f},
            .frustum_culling = true,
            .wireframe       = false
        });

        // Shared primitives
        sphere_mesh_ = Mesh::create_sphere(32, 32);
        cube_mesh_ = Mesh::create_cube();
        plane_mesh_ = Mesh::create_plane();

        // -----------------------------------------------------------------
        // Materials
        // -----------------------------------------------------------------
        floor_mat_ = Material{
            .name              = "GlossyFloor",
            .base_color_factor = {0.14f, 0.16f, 0.20f, 1.0f},
            .metallic_factor   = 0.25f,
            .roughness_factor  = 0.24f
        };

        // 2 opaque materials deliberately interleaved across 16 draws to prove sorting collapses binds
        dark_metal_mat_ = Material{
            .name              = "BrushedSteel",
            .base_color_factor = {0.82f, 0.85f, 0.90f, 1.0f},
            .metallic_factor   = 0.95f,
            .roughness_factor  = 0.22f
        };

        satin_ceramic_mat_ = Material{
            .name              = "SatinCeramic",
            .base_color_factor = {0.88f, 0.86f, 0.82f, 1.0f},
            .metallic_factor   = 0.05f,
            .roughness_factor  = 0.42f
        };

        offscreen_mat_ = Material{
            .name              = "OffscreenCluster",
            .base_color_factor = {0.95f, 0.55f, 0.15f, 1.0f},
            .metallic_factor   = 0.15f,
            .roughness_factor  = 0.55f
        };

        // Emissive marker spheres for the 3 orbiting RGB point lights
        const std::array<glm::vec3, 3> light_colors = {
            {
                {1.00f, 0.25f, 0.15f}, // Warm red-orange
                {0.15f, 1.00f, 0.38f}, // Emerald green
                {0.20f, 0.55f, 1.00f}, // Electric blue
            }
        };
        for (size_t i = 0; i < light_colors.size(); ++i) {
            light_marker_mats_[i] = Material{
                .name              = "LightMarker_" + std::to_string(i),
                .base_color_factor = {0.02f, 0.02f, 0.02f, 1.0f},
                .emissive_factor   = light_colors[i] * 2.2f,
                .metallic_factor   = 0.0f,
                .roughness_factor  = 1.0f
            };
        }

        // 3 translucent glass panes (AlphaMode::Blend, double_sided = true)
        glass_mats_[0] = Material{
            .name              = "RedGlass",
            .base_color_factor = {0.95f, 0.18f, 0.22f, 0.45f},
            .metallic_factor   = 0.1f,
            .roughness_factor  = 0.15f,
            .alpha_mode        = AlphaMode::Blend,
            .double_sided      = true
        };
        glass_mats_[1] = Material{
            .name              = "GreenGlass",
            .base_color_factor = {0.18f, 0.92f, 0.42f, 0.45f},
            .metallic_factor   = 0.1f,
            .roughness_factor  = 0.15f,
            .alpha_mode        = AlphaMode::Blend,
            .double_sided      = true
        };
        glass_mats_[2] = Material{
            .name              = "BlueGlass",
            .base_color_factor = {0.20f, 0.52f, 0.98f, 0.45f},
            .metallic_factor   = 0.1f,
            .roughness_factor  = 0.15f,
            .alpha_mode        = AlphaMode::Blend,
            .double_sided      = true
        };

        CORE_INFO("ScenePipelineTestLayer initialized (orbit 360 deg with RMB to verify transparent sort & frustum culling)");
    }

    void on_update(SystemContext& context, const float dt) override {
        time_ += dt;
        camera_controller_.on_update(camera_);
    }

    void on_event(SystemContext& context, Event& event) override {
        camera_controller_.on_event(camera_, event);
    }

    void on_render(SystemContext& context, const float dt) override {
        const uint32_t w = context.window.width();
        const uint32_t h = context.window.height();
        if (w == 0 || h == 0) return;

        auto& renderer = context.renderer;

        const CameraUniformData camera_data{
            .view            = camera_.view(),
            .projection      = camera_.projection(),
            .view_projection = camera_.view_projection(),
            .position        = glm::vec4(camera_.position(), 1.0f)
        };
        const FrameUniformData frame_data{
            .viewport_size = {static_cast<float>(w), static_cast<float>(h)},
            .time          = time_,
            .delta_time    = dt
        };

        renderer.begin_scene(camera_data, frame_data);

        // -----------------------------------------------------------------
        // 1. Lighting UBO: Dim cool moonlight + 3 orbiting RGB point lights
        // -----------------------------------------------------------------
        renderer.set_directional_light(DirectionalLight{
            .direction = {0.35f, 0.85f, 0.40f},
            .color     = {0.75f, 0.82f, 1.00f},
            .intensity = 0.55f
        });
        renderer.set_ambient_light({0.55f, 0.65f, 0.85f}, 0.06f);

        const std::array<glm::vec3, 3> light_colors = {
            {
                {1.00f, 0.25f, 0.15f},
                {0.15f, 1.00f, 0.38f},
                {0.20f, 0.55f, 1.00f},
            }
        };

        for (size_t i = 0; i < 3; ++i) {
            const float angle = time_ * 0.75f + static_cast<float>(i) * (glm::two_pi<float>() / 3.0f);
            const float y = 0.85f + 0.45f * std::sin(time_ * 1.6f + static_cast<float>(i) * 2.1f);
            const glm::vec3 pos{std::cos(angle) * 3.8f, y, std::sin(angle) * 3.8f};

            renderer.submit_point_light(PointLight{
                .position  = pos,
                .color     = light_colors[i],
                .intensity = 18.0f,
                .radius    = 11.0f
            });

            // Small emissive bulb marking each point light's position
            glm::mat4 bulb_xf(1.0f);
            bulb_xf = glm::translate(bulb_xf, pos);
            bulb_xf = glm::scale(bulb_xf, glm::vec3(0.24f));
            renderer.submit(sphere_mesh_.get(), bulb_xf, &light_marker_mats_[i]);
        }

        // -----------------------------------------------------------------
        // 2. Floor Plane
        // -----------------------------------------------------------------
        {
            glm::mat4 floor_xf(1.0f);
            floor_xf = glm::translate(floor_xf, {0.0f, -1.5f, 0.0f});
            floor_xf = glm::scale(floor_xf, {16.0f, 1.0f, 16.0f});
            renderer.submit(plane_mesh_.get(), floor_xf, &floor_mat_);
        }

        // -----------------------------------------------------------------
        // 3. 16 Interleaved Opaque Objects (alternating meshes & materials)
        //    Opaque sorting must collapse all 16 draws to 2 material binds!
        // -----------------------------------------------------------------
        for (uint32_t i = 0; i < INTERLEAVED_COUNT; ++i) {
            const float angle = (static_cast<float>(i) / static_cast<float>(INTERLEAVED_COUNT)) * glm::two_pi<float>();
            const float rad = (i % 2 == 0) ? 4.4f : 3.2f;
            const glm::vec3 pos{std::cos(angle) * rad, -0.85f, std::sin(angle) * rad};

            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, pos);
            xf = glm::rotate(xf, -angle, {0.0f, 1.0f, 0.0f});
            xf = glm::scale(xf, glm::vec3(0.95f));

            const Mesh* mesh = (i % 2 == 0) ? sphere_mesh_.get() : cube_mesh_.get();
            const Material* mat = (i % 2 == 0) ? &dark_metal_mat_ : &satin_ceramic_mat_;
            renderer.submit(mesh, xf, mat);
        }

        // -----------------------------------------------------------------
        // 4. 12 Behind-Camera Cubes (z = +35) to verify Frustum Culling
        //    Culled on startup; orbit 180 deg & zoom out to see them appear!
        // -----------------------------------------------------------------
        for (uint32_t i = 0; i < OFFSCREEN_COUNT; ++i) {
            const float x = -5.5f + static_cast<float>(i) * 1.0f;
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {x, 0.0f, 35.0f});
            xf = glm::scale(xf, glm::vec3(0.75f));
            renderer.submit(cube_mesh_.get(), xf, &offscreen_mat_);
        }

        // -----------------------------------------------------------------
        // 5. 3 Overlapping Translucent Panes (submitted deliberately out of order)
        //    Order submitted: Front (Blue) -> Back (Red) -> Middle (Green)
        //    Back-to-front sort guarantees correct alpha blending from any angle!
        // -----------------------------------------------------------------
        auto submit_glass_pane = [&](const glm::vec3& pos, const Material& mat) {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, pos);
            xf = glm::rotate(xf, glm::half_pi<float>(), {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, {2.1f, 1.0f, 2.2f});
            renderer.submit(plane_mesh_.get(), xf, &mat);
        };

        submit_glass_pane({0.55f, 0.25f, 1.25f}, glass_mats_[2]);   // Front:  Blue
        submit_glass_pane({-0.55f, 0.25f, -1.25f}, glass_mats_[0]); // Back:   Red
        submit_glass_pane({0.00f, 0.25f, 0.00f}, glass_mats_[1]);   // Middle: Green

        renderer.end_scene(nullptr, w, h);

        // -----------------------------------------------------------------
        // 6. Frame-1 Assertions + Live Stats Logging on Change
        // -----------------------------------------------------------------
        const RenderStats& s = renderer.stats();
        if (!verified_) {
            // 1 floor + 16 interleaved + 3 light bulbs + 12 offscreen + 3 glass = 35 total
            CORE_ASSERT(s.submitted_submeshes == 35, "Unexpected total submitted submesh count");
            CORE_ASSERT(s.culled_submeshes == OFFSCREEN_COUNT, "Expected all 12 behind-camera cubes to be frustum-culled");
            CORE_ASSERT(s.opaque_draws == 20, "Expected 20 visible opaque draws");
            CORE_ASSERT(s.transparent_draws == 3, "Expected 3 transparent draws");
            CORE_ASSERT(s.draw_calls == s.shadow_draws + 23, "Expected 23 geometry draws plus shadow pass draws");
            // 6 unique opaque materials (floor + 2 interleaved + 3 bulbs) + 3 transparent = 9 binds
            CORE_ASSERT(s.material_binds == 9, "Opaque sorting failed to deduplicate interleaved material binds");
            CORE_ASSERT(s.point_light_count == 3, "Expected 3 active point lights");

            CORE_INFO("Step 5 assertions passed! (submitted={}, culled={}, opaque={}, transparent={}, mat_binds={}, mesh_binds={}, tris={})",
                      s.submitted_submeshes, s.culled_submeshes, s.opaque_draws, s.transparent_draws,
                      s.material_binds, s.mesh_binds, s.triangle_count);

            last_logged_culled_ = s.culled_submeshes;
            verified_ = true;
        }
        else if (s.culled_submeshes != last_logged_culled_) {
            CORE_INFO("[RenderStats] visible={}/{} | culled={} | opaque={} | transparent={} | mat_binds={} | mesh_binds={}",
                      s.draw_calls, s.submitted_submeshes, s.culled_submeshes,
                      s.opaque_draws, s.transparent_draws, s.material_binds, s.mesh_binds);
            last_logged_culled_ = s.culled_submeshes;
        }

        if (verified_ && settings_test_stage_ < 5) {
            auto cfg = renderer.settings();

            switch (settings_test_stage_) {
                case 0: // 1. Shadow resolution resize + shadows off
                    cfg.shadows.resolution = 1024;
                    cfg.shadows.enabled = false;
                    renderer.set_settings(cfg);
                    CORE_ASSERT(renderer.shadow_framebuffer()->width() == 1024, "ShadowPass failed to resize FBO");
                    break;

                case 1: // Verify previous frame ran with 0 shadow draws, then disable bloom & drop to 1x MSAA
                    CORE_ASSERT(s.shadow_draws == 0, "Expected 0 shadow draws with shadows disabled");
                    cfg.post_process.bloom_enabled = false;
                    cfg.post_process.msaa_samples = 1;
                    renderer.set_settings(cfg);
                    break;

                case 2: // Verify 1x HDR target owns depth, then re-enable bloom & 4x MSAA
                    CORE_ASSERT(renderer.hdr_framebuffer()->has_depth_attachment(), "1x HDR FBO should own depth");
                    cfg.post_process.bloom_enabled = true;
                    cfg.post_process.msaa_samples = 4;
                    cfg.shadows.enabled = true;
                    cfg.shadows.resolution = 2048;
                    renderer.set_settings(cfg);
                    CORE_ASSERT(renderer.shadow_framebuffer()->width() == 2048, "ShadowPass failed to restore 2048");
                    break;

                case 3: // Verify 4x MSAA restored (depth moved back to hdr_msaa_fbo_)
                    CORE_ASSERT(!renderer.hdr_framebuffer()->has_depth_attachment(), "4x resolve HDR FBO should not own depth");
                    CORE_ASSERT(s.shadow_draws > 0, "Expected shadow draws after re-enabling shadows");
                    CORE_INFO("All on_settings_changed() & fallback assertions passed!");
                    break;

                default:
                    break;
            }
            ++settings_test_stage_;
        }
    }

    void on_detach(SystemContext& context) override {
        // Restore default clear settings when detaching
        context.renderer.set_settings(SceneRenderSettings{});
    }

private:
    static constexpr uint32_t INTERLEAVED_COUNT = 16;
    static constexpr uint32_t OFFSCREEN_COUNT = 12;

    Camera camera_;
    CameraController camera_controller_;

    std::shared_ptr<Mesh> sphere_mesh_;
    std::shared_ptr<Mesh> cube_mesh_;
    std::shared_ptr<Mesh> plane_mesh_;

    Material floor_mat_;
    Material dark_metal_mat_;
    Material satin_ceramic_mat_;
    Material offscreen_mat_;
    std::array<Material, 3> light_marker_mats_;
    std::array<Material, 3> glass_mats_;

    float time_{0.0f};
    bool verified_{false};
    uint32_t last_logged_culled_{0};
    uint32_t settings_test_stage_{0};
};
