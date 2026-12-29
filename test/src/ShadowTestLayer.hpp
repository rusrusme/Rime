//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Camera.hpp"
#include "render/CameraController.hpp"
#include "render/Framebuffer.hpp"
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/SceneRenderer.hpp"
#include "render/ShaderData.hpp"
#include "render/Texture.hpp"

using namespace engine;

class ShadowTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        const float aspect = context.window.height() > 0
                             ? static_cast<float>(context.window.width()) / static_cast<float>(context.window.height())
                             : 16.0f / 9.0f;

        // Near=0.2, Far=240, max_distance=160, lambda=0.65 places splits around ~15m, ~32m, ~62m, 160m
        camera_ = Camera(45.0f, aspect, 0.2f, 240.0f);
        camera_.set_target({0.0f, 1.2f, -10.0f});
        camera_.set_distance(22.0f);
        camera_.orbit(12.0f, -6.0f);

        context.renderer.set_settings(SceneRenderSettings{
            .clear_color     = {0.42f, 0.62f, 0.86f, 1.0f},
            .frustum_culling = true,
            .wireframe       = false,
            .shadows         = {
                .enabled        = true,
                .resolution     = SHADOW_RES,
                .max_distance   = 160.0f,
                .split_lambda   = 0.65f,
                .depth_bias     = 0.0005f,
                .normal_bias    = 1.5f,
                .caster_padding = 250.0f,
                .debug_cascades = DEBUG_CASCADES
            }
        });

        // -----------------------------------------------------------------
        // 0. Shadow Framebuffer & Texture Array Assertions
        // -----------------------------------------------------------------
        const Framebuffer* shadow_fbo = context.renderer.shadow_framebuffer();
        CORE_ASSERT(shadow_fbo != nullptr && shadow_fbo->valid(), "Shadow framebuffer invalid");
        CORE_ASSERT(shadow_fbo->width() == SHADOW_RES && shadow_fbo->height() == SHADOW_RES,
                    "Shadow framebuffer resolution mismatch");
        CORE_ASSERT(shadow_fbo->depth_attachment().valid() && shadow_fbo->depth_attachment().is_array(),
                    "Shadow depth attachment must be a valid GL_TEXTURE_2D_ARRAY");
        CORE_ASSERT(shadow_fbo->depth_attachment().layers() == SHADOW_CASCADE_COUNT,
                    "Shadow depth attachment layer count must match SHADOW_CASCADE_COUNT");

        // -----------------------------------------------------------------
        // 1. Primitives & Procedural Cutout Texture
        // -----------------------------------------------------------------
        plane_mesh_ = Mesh::create_plane();
        cube_mesh_ = Mesh::create_cube();
        sphere_mesh_ = Mesh::create_sphere(32, 32);
        cylinder_mesh_ = Mesh::create_cylinder(32);
        pyramid_mesh_ = Mesh::create_pyramid();

        cutout_grate_tex_ = create_cutout_grate_texture(256);

        // -----------------------------------------------------------------
        // 2. Materials
        // -----------------------------------------------------------------
        runway_mat_ = Material{
            .name              = "ShadowRunway",
            .base_color_factor = {0.72f, 0.74f, 0.76f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.88f
        };

        pedestal_mat_ = Material{
            .name              = "PedestalStone",
            .base_color_factor = {0.58f, 0.56f, 0.52f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.78f
        };

        hero_sphere_mat_ = Material{
            .name              = "HeroSphere",
            .base_color_factor = {0.86f, 0.34f, 0.24f, 1.0f},
            .metallic_factor   = 0.15f,
            .roughness_factor  = 0.32f
        };

        floating_cube_mat_ = Material{
            .name              = "FloatingCaster",
            .base_color_factor = {0.92f, 0.72f, 0.24f, 1.0f},
            .metallic_factor   = 0.60f,
            .roughness_factor  = 0.28f
        };

        pillar_mat_ = Material{
            .name              = "ColonnadePillar",
            .base_color_factor = {0.66f, 0.69f, 0.74f, 1.0f},
            .metallic_factor   = 0.05f,
            .roughness_factor  = 0.72f
        };

        offscreen_caster_mat_ = Material{
            .name              = "OffscreenMonolith",
            .base_color_factor = {0.90f, 0.45f, 0.18f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.65f
        };

        cutout_grate_mat_ = Material{
            .name              = "CutoutGrate",
            .albedo_map        = cutout_grate_tex_,
            .base_color_factor = {0.28f, 0.78f, 0.46f, 1.0f},
            .metallic_factor   = 0.10f,
            .roughness_factor  = 0.45f,
            .alpha_cutoff      = 0.5f,
            .alpha_mode        = AlphaMode::Mask,
            .double_sided      = true
        };

        glass_pane_mat_ = Material{
            .name              = "TranslucentGlass",
            .base_color_factor = {0.20f, 0.56f, 0.96f, 0.40f},
            .metallic_factor   = 0.10f,
            .roughness_factor  = 0.14f,
            .alpha_mode        = AlphaMode::Blend,
            .double_sided      = true
        };

        CORE_INFO("ShadowTestLayer initialized (debug_cascades={}, RMB orbit, MMB pan, Scroll zoom)",
                  DEBUG_CASCADES);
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

        renderer.begin_scene(
            CameraUniformData{
                .view            = camera_.view(),
                .projection      = camera_.projection(),
                .view_projection = camera_.view_projection(),
                .position        = glm::vec4(camera_.position(), 1.0f)
            },
            FrameUniformData{
                .viewport_size = {static_cast<float>(w), static_cast<float>(h)},
                .time          = time_,
                .delta_time    = dt
            }
        );

        // Steady warm afternoon sun from right / slightly behind camera so off-camera and pillar shadows sweep left across the runway
        renderer.set_directional_light(DirectionalLight{
            .direction    = {0.52f, 0.50f, 0.69f},
            .color        = {1.00f, 0.95f, 0.86f},
            .intensity    = 2.6f,
            .cast_shadows = true
        });
        renderer.set_ambient_light({0.58f, 0.70f, 0.92f}, 0.18f);

        // -----------------------------------------------------------------
        // 1. Long Ground Runway (z in [-167, +23]) spanning all 4 cascades
        // -----------------------------------------------------------------
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 0.0f, -72.0f});
            xf = glm::scale(xf, {50.0f, 1.0f, 190.0f});
            renderer.submit(plane_mesh_.get(), xf, &runway_mat_);
        }

        // -----------------------------------------------------------------
        // 2. Behind-Camera Tall Monolith (frustum-culled from main camera,
        //    still casts a diagonal shadow onto the foreground runway)
        // -----------------------------------------------------------------
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {6.5f, 7.0f, 18.0f});
            xf = glm::scale(xf, {2.4f, 14.0f, 2.4f});
            renderer.submit(cube_mesh_.get(), xf, &offscreen_caster_mat_);
        }

        // -----------------------------------------------------------------
        // 3. Foreground Hero Cluster (self-shadowing, moving caster,
        //    alpha-masked cutout shadow, non-casting translucent receiver)
        // -----------------------------------------------------------------
        // Pedestal + sphere + hovering rotating cube
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {3.2f, 0.6f, -4.0f});
            xf = glm::scale(xf, {1.6f, 1.2f, 1.6f});
            renderer.submit(cube_mesh_.get(), xf, &pedestal_mat_);
        }
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {3.2f, 1.7f, -4.0f});
            renderer.submit(sphere_mesh_.get(), xf, &hero_sphere_mat_);
        }
        {
            const float bob = 0.25f * std::sin(time_ * 2.0f);
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {3.2f, 3.6f + bob, -4.0f});
            xf = glm::rotate(xf, time_ * 0.7f, {0.0f, 1.0f, 0.0f});
            xf = glm::rotate(xf, time_ * 0.45f, {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, glm::vec3(1.1f));
            renderer.submit(cube_mesh_.get(), xf, &floating_cube_mat_);
        }

        // Pyramid & tall cylinder (test sloped faces and curved self-shadowing)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {-1.2f, 1.25f, -11.5f});
            xf = glm::scale(xf, {2.5f, 2.5f, 2.5f});
            renderer.submit(pyramid_mesh_.get(), xf, &pedestal_mat_);
        }
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {1.8f, 1.8f, -13.0f});
            xf = glm::scale(xf, {1.2f, 3.6f, 1.2f});
            renderer.submit(cylinder_mesh_.get(), xf, &pillar_mat_);
        }

        // Upright alpha-masked cutout grate (casts perforated shadow via ALPHA_TEST variant)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {-3.5f, 1.5f, -3.0f});
            xf = glm::rotate(xf, -0.35f, {0.0f, 1.0f, 0.0f});
            xf = glm::rotate(xf, glm::half_pi<float>(), {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, {3.0f, 1.0f, 3.0f});
            renderer.submit(plane_mesh_.get(), xf, &cutout_grate_mat_);
        }

        // Upright translucent glass pane (receives shadows, casts NONE)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.2f, 1.5f, -3.0f});
            xf = glm::rotate(xf, glm::half_pi<float>(), {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, {2.6f, 1.0f, 3.0f});
            renderer.submit(plane_mesh_.get(), xf, &glass_pane_mat_);
        }

        // -----------------------------------------------------------------
        // 4. Cascade-Span Colonnade (8 pairs from z = -16 to z = -128)
        // -----------------------------------------------------------------
        for (uint32_t i = 0; i < PILLAR_PAIRS; ++i) {
            const float z = -16.0f - static_cast<float>(i) * 16.0f;

            glm::mat4 left_xf(1.0f);
            left_xf = glm::translate(left_xf, {-8.5f, 3.5f, z});
            left_xf = glm::scale(left_xf, {1.4f, 7.0f, 1.4f});
            renderer.submit(cube_mesh_.get(), left_xf, &pillar_mat_);

            glm::mat4 right_xf(1.0f);
            right_xf = glm::translate(right_xf, {8.5f, 3.5f, z});
            right_xf = glm::scale(right_xf, {1.4f, 7.0f, 1.4f});
            renderer.submit(cube_mesh_.get(), right_xf, &pillar_mat_);
        }

        renderer.end_scene(nullptr, w, h);

        // -----------------------------------------------------------------
        // 5. Frame-1 Assertions + Live Shadow/Culling Stats Logging
        // -----------------------------------------------------------------
        const RenderStats& s = renderer.stats();
        if (!verified_) {
            // 1 runway + 1 offscreen monolith + 7 hero objects + 16 pillars = 25
            CORE_ASSERT(s.submitted_submeshes == 25, "Unexpected total submitted submesh count");
            CORE_ASSERT(s.transparent_draws == 1, "Expected 1 translucent glass pane");
            CORE_ASSERT(s.culled_submeshes >= 1, "Expected behind-camera monolith to be frustum-culled");
            CORE_ASSERT(s.shadow_draws > 0, "Expected CSM shadow pass to submit casters");

            CORE_INFO("ShadowTestLayer assertions passed! (submitted={}, culled={}, shadow_draws={}, opaque={}, transparent={}, draws={}, tris={})",
                      s.submitted_submeshes, s.culled_submeshes, s.shadow_draws,
                      s.opaque_draws, s.transparent_draws, s.draw_calls, s.triangle_count);

            last_logged_shadow_draws_ = s.shadow_draws;
            last_logged_culled_ = s.culled_submeshes;
            verified_ = true;
        }
        else if (s.shadow_draws != last_logged_shadow_draws_ || s.culled_submeshes != last_logged_culled_) {
            CORE_INFO("[ShadowStats] shadow_draws={} | visible={}/{} | culled={} | draws={}",
                      s.shadow_draws, s.opaque_draws + s.transparent_draws, s.submitted_submeshes,
                      s.culled_submeshes, s.draw_calls);
            last_logged_shadow_draws_ = s.shadow_draws;
            last_logged_culled_ = s.culled_submeshes;
        }
    }

    void on_detach(SystemContext& context) override {
        context.renderer.set_settings(SceneRenderSettings{});
    }

private:
    static std::shared_ptr<Texture2D> create_cutout_grate_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);

                const bool border = (u < 0.09f || u > 0.91f || v < 0.09f || v > 0.91f);
                const float cx = u - 0.5f;
                const float cy = v - 0.5f;
                const float r = std::sqrt(cx * cx + cy * cy);
                const bool hub = r < 0.16f;
                const bool bars = (std::abs(cx) < 0.055f || std::abs(cy) < 0.055f);

                const bool opaque = border || hub || bars;
                const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
                pixels[idx + 0] = 240;
                pixels[idx + 1] = 240;
                pixels[idx + 2] = 240;
                pixels[idx + 3] = opaque ? 255 : 0;
            }
        }
        return std::make_shared<Texture2D>(TextureSpec{
                                               .width            = size,
                                               .height           = size,
                                               .format           = TextureFormat::SRGBA8,
                                               .min_filter       = TextureFilter::Nearest,
                                               .mag_filter       = TextureFilter::Nearest,
                                               .wrap_s           = TextureWrap::ClampToEdge,
                                               .wrap_t           = TextureWrap::ClampToEdge,
                                               .generate_mipmaps = false
                                           }, pixels.data(), pixels.size());
    }

    static constexpr uint32_t SHADOW_RES = 2048;
    static constexpr uint32_t PILLAR_PAIRS = 8;
    static constexpr bool DEBUG_CASCADES = false; // Flip to true to visualize cascade split bands

    Camera camera_;
    CameraController camera_controller_;

    std::shared_ptr<Mesh> plane_mesh_;
    std::shared_ptr<Mesh> cube_mesh_;
    std::shared_ptr<Mesh> sphere_mesh_;
    std::shared_ptr<Mesh> cylinder_mesh_;
    std::shared_ptr<Mesh> pyramid_mesh_;

    std::shared_ptr<Texture2D> cutout_grate_tex_;

    Material runway_mat_;
    Material pedestal_mat_;
    Material hero_sphere_mat_;
    Material floating_cube_mat_;
    Material pillar_mat_;
    Material offscreen_caster_mat_;
    Material cutout_grate_mat_;
    Material glass_pane_mat_;

    float time_{0.0f};
    bool verified_{false};
    uint32_t last_logged_shadow_draws_{0};
    uint32_t last_logged_culled_{0};
};
