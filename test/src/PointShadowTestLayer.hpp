//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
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
#include "render/Texture.hpp"

using namespace engine;

class PointShadowTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        const float aspect = context.window.height() > 0
                             ? static_cast<float>(context.window.width()) / static_cast<float>(context.window.height())
                             : 16.0f / 9.0f;

        camera_ = Camera(45.0f, aspect, 0.2f, 150.0f);
        camera_.set_target({0.0f, 2.0f, -1.0f});
        camera_.set_distance(17.5f);
        camera_.orbit(10.0f, -4.0f);

        // Disable directional CSM so shadow_draws isolates PointShadowPass cleanly
        context.renderer.set_settings(SceneRenderSettings{
            .clear_color     = {0.03f, 0.04f, 0.06f, 1.0f},
            .frustum_culling = true,
            .wireframe       = false,
            .shadows         = {
                .enabled = false
            },
            .point_shadows = {
                .enabled     = true,
                .resolution  = POINT_SHADOW_RES,
                .near_plane  = 0.1f,
                .depth_bias  = 0.015f,
                .normal_bias = 1.5f,
                .pcf_radius  = 1.5f
            }
        });

        // -----------------------------------------------------------------
        // 0. Point Shadow Cubemap-Array Resource Assertions
        // -----------------------------------------------------------------
        CORE_ASSERT(context.renderer.point_shadow_map_id() != 0,
                    "Point shadow cubemap array texture ID must be valid");
        CORE_ASSERT(context.renderer.settings().point_shadows.resolution == POINT_SHADOW_RES,
                    "Point shadow resolution setting mismatch");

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
        floor_mat_ = Material{
            .name              = "PavilionFloor",
            .base_color_factor = {0.62f, 0.64f, 0.68f, 1.0f},
            .metallic_factor   = 0.05f,
            .roughness_factor  = 0.58f
        };

        wall_mat_ = Material{
            .name              = "PavilionWall",
            .base_color_factor = {0.74f, 0.75f, 0.78f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.85f
        };

        beam_mat_ = Material{
            .name              = "CeilingBeam",
            .base_color_factor = {0.52f, 0.54f, 0.58f, 1.0f},
            .metallic_factor   = 0.15f,
            .roughness_factor  = 0.70f
        };

        pedestal_mat_ = Material{
            .name              = "PedestalStone",
            .base_color_factor = {0.58f, 0.56f, 0.52f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.76f
        };

        hero_sphere_mat_ = Material{
            .name              = "HeroSphere",
            .base_color_factor = {0.86f, 0.36f, 0.24f, 1.0f},
            .metallic_factor   = 0.20f,
            .roughness_factor  = 0.30f
        };

        floating_cube_mat_ = Material{
            .name              = "FloatingCaster",
            .base_color_factor = {0.92f, 0.74f, 0.26f, 1.0f},
            .metallic_factor   = 0.60f,
            .roughness_factor  = 0.28f
        };

        pillar_mat_ = Material{
            .name              = "CornerPillar",
            .base_color_factor = {0.68f, 0.70f, 0.74f, 1.0f},
            .metallic_factor   = 0.05f,
            .roughness_factor  = 0.68f
        };

        cutout_grate_mat_ = Material{
            .name              = "CutoutGrate",
            .albedo_map        = cutout_grate_tex_,
            .base_color_factor = {0.28f, 0.80f, 0.48f, 1.0f},
            .metallic_factor   = 0.10f,
            .roughness_factor  = 0.45f,
            .alpha_cutoff      = 0.5f,
            .alpha_mode        = AlphaMode::Mask,
            .double_sided      = true
        };

        glass_pane_mat_ = Material{
            .name              = "TranslucentGlass",
            .base_color_factor = {0.22f, 0.58f, 0.96f, 0.38f},
            .metallic_factor   = 0.10f,
            .roughness_factor  = 0.14f,
            .alpha_mode        = AlphaMode::Blend,
            .double_sided      = true
        };

        const std::array<glm::vec3, 3> shadow_light_colors = {
            {
                {1.00f, 0.68f, 0.25f}, // Warm amber
                {0.20f, 0.68f, 1.00f}, // Cyan-blue
                {1.00f, 0.24f, 0.58f}, // Magenta-rose
            }
        };
        for (size_t i = 0; i < shadow_light_colors.size(); ++i) {
            light_bulb_mats_[i] = Material{
                .name              = "PointShadowBulb_" + std::to_string(i),
                .base_color_factor = {0.02f, 0.02f, 0.02f, 1.0f},
                .emissive_factor   = shadow_light_colors[i] * 2.6f,
                .metallic_factor   = 0.0f,
                .roughness_factor  = 1.0f
            };
        }

        fill_bulb_mat_ = Material{
            .name              = "UnshadowedFillBulb",
            .base_color_factor = {0.02f, 0.02f, 0.02f, 1.0f},
            .emissive_factor   = {0.72f, 0.84f, 1.00f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 1.0f
        };

        CORE_INFO("PointShadowTestLayer initialized (res={}x{}, 3 orbiting shadow casters + 1 unshadowed fill + 1 culled light | RMB orbit, MMB pan, Scroll zoom)",
                  POINT_SHADOW_RES, POINT_SHADOW_RES);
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

        // Disable directional light so all shadows come exclusively from point lights
        renderer.set_directional_light(DirectionalLight{
            .direction    = {0.0f, 1.0f, 0.0f},
            .color        = {0.0f, 0.0f, 0.0f},
            .intensity    = 0.0f,
            .cast_shadows = false
        });
        renderer.set_ambient_light({0.45f, 0.52f, 0.68f}, 0.05f);

        // -----------------------------------------------------------------
        // 1. Point Lights:
        //    - 3 orbiting RGB/colored shadow-casting lights (cast_shadows = true)
        //    - 1 overhead unshadowed fill light (cast_shadows = false)
        //    - 1 behind-camera shadow-casting light (frustum-culled by PointShadowPass)
        // -----------------------------------------------------------------
        const std::array<glm::vec3, 3> shadow_light_colors = {
            {
                {1.00f, 0.68f, 0.25f},
                {0.20f, 0.68f, 1.00f},
                {1.00f, 0.24f, 0.58f},
            }
        };

        for (size_t i = 0; i < 3; ++i) {
            const float angle = time_ * 0.55f + static_cast<float>(i) * (glm::two_pi<float>() / 3.0f);
            const float y = 2.25f + 0.75f * std::sin(time_ * 1.4f + static_cast<float>(i) * 2.1f);
            const glm::vec3 pos{std::cos(angle) * 2.65f, y, std::sin(angle) * 2.65f};

            renderer.submit_point_light(PointLight{
                .position     = pos,
                .color        = shadow_light_colors[i],
                .intensity    = 24.0f,
                .radius       = 17.0f,
                .cast_shadows = true
            });

            // Single-sided emissive marker bulb (back-face culled from inside during shadow pass)
            glm::mat4 bulb_xf(1.0f);
            bulb_xf = glm::translate(bulb_xf, pos);
            bulb_xf = glm::scale(bulb_xf, glm::vec3(0.18f));
            renderer.submit(sphere_mesh_.get(), bulb_xf, &light_bulb_mats_[i]);
        }

        // Unshadowed soft fill light (verifies cast_shadows = false opt-in)
        {
            const glm::vec3 fill_pos{0.0f, 5.2f, 3.2f};
            renderer.submit_point_light(PointLight{
                .position     = fill_pos,
                .color        = {0.72f, 0.84f, 1.00f},
                .intensity    = 4.0f,
                .radius       = 15.0f,
                .cast_shadows = false
            });

            glm::mat4 bulb_xf(1.0f);
            bulb_xf = glm::translate(bulb_xf, fill_pos);
            bulb_xf = glm::scale(bulb_xf, glm::vec3(0.14f));
            renderer.submit(sphere_mesh_.get(), bulb_xf, &fill_bulb_mat_);
        }

        // Behind-camera shadow-casting light (culled against camera frustum -> 0 shadow draws)
        renderer.submit_point_light(PointLight{
            .position     = {0.0f, 2.0f, 48.0f},
            .color        = {1.0f, 1.0f, 1.0f},
            .intensity    = 20.0f,
            .radius       = 4.0f,
            .cast_shadows = true
        });

        // -----------------------------------------------------------------
        // 2. Open-Front Pavilion Shell (receives shadows on -Y, -Z, +/-X, +Y)
        // -----------------------------------------------------------------
        // Floor (-Y)
        {
            glm::mat4 xf(1.0f);
            xf = glm::scale(xf, {18.0f, 1.0f, 18.0f});
            renderer.submit(plane_mesh_.get(), xf, &floor_mat_);
        }
        // Back wall (-Z)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 3.5f, -9.0f});
            xf = glm::scale(xf, {18.4f, 7.0f, 0.4f});
            renderer.submit(cube_mesh_.get(), xf, &wall_mat_);
        }
        // Left wall (-X)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {-9.0f, 3.5f, 0.0f});
            xf = glm::scale(xf, {0.4f, 7.0f, 18.0f});
            renderer.submit(cube_mesh_.get(), xf, &wall_mat_);
        }
        // Right wall (+X)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {9.0f, 3.5f, 0.0f});
            xf = glm::scale(xf, {0.4f, 7.0f, 18.0f});
            renderer.submit(cube_mesh_.get(), xf, &wall_mat_);
        }
        // Overhead cross-beams (+Y receiver for upward shadows)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 6.8f, -2.0f});
            xf = glm::scale(xf, {18.0f, 0.45f, 1.5f});
            renderer.submit(cube_mesh_.get(), xf, &beam_mat_);
        }
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 6.8f, -2.0f});
            xf = glm::scale(xf, {1.5f, 0.45f, 14.0f});
            renderer.submit(cube_mesh_.get(), xf, &beam_mat_);
        }

        // -----------------------------------------------------------------
        // 3. Central Hero Cluster (360 deg radial shadows & moving caster)
        // -----------------------------------------------------------------
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 0.55f, 0.0f});
            xf = glm::scale(xf, {1.5f, 1.1f, 1.5f});
            renderer.submit(cube_mesh_.get(), xf, &pedestal_mat_);
        }
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 1.65f, 0.0f});
            renderer.submit(sphere_mesh_.get(), xf, &hero_sphere_mat_);
        }
        {
            const float bob = 0.25f * std::sin(time_ * 2.0f);
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 3.55f + bob, 0.0f});
            xf = glm::rotate(xf, time_ * 0.75f, {0.0f, 1.0f, 0.0f});
            xf = glm::rotate(xf, time_ * 0.45f, {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, glm::vec3(1.05f));
            renderer.submit(cube_mesh_.get(), xf, &floating_cube_mat_);
        }

        // -----------------------------------------------------------------
        // 4. Outer Ring Casters (cylinders, pyramid, alpha-masked grate,
        //    non-casting translucent glass pane)
        // -----------------------------------------------------------------
        constexpr std::array<glm::vec2, 4> pillar_xz = {
            {
                {-4.6f, -4.2f},
                {4.6f, -4.2f},
                {-4.6f, 4.2f},
                {4.6f, 4.2f},
            }
        };
        for (const glm::vec2& p : pillar_xz) {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {p.x, 2.0f, p.y});
            xf = glm::scale(xf, {1.1f, 4.0f, 1.1f});
            renderer.submit(cylinder_mesh_.get(), xf, &pillar_mat_);
        }

        // Pyramid (sloped-face self-shadowing across cubemap seams)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {-4.8f, 1.1f, 0.0f});
            xf = glm::scale(xf, {2.2f, 2.2f, 2.2f});
            renderer.submit(pyramid_mesh_.get(), xf, &pedestal_mat_);
        }

        // Upright alpha-masked cutout grate (casts perforated point shadows onto right wall & floor)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {4.8f, 1.75f, -0.5f});
            xf = glm::rotate(xf, -1.35f, {0.0f, 1.0f, 0.0f});
            xf = glm::rotate(xf, glm::half_pi<float>(), {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, {3.0f, 1.0f, 3.0f});
            renderer.submit(plane_mesh_.get(), xf, &cutout_grate_mat_);
        }

        // Upright translucent glass pane (receives point lights/shadows, casts NONE)
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {-1.6f, 1.5f, 4.2f});
            xf = glm::rotate(xf, 0.35f, {0.0f, 1.0f, 0.0f});
            xf = glm::rotate(xf, glm::half_pi<float>(), {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, {2.4f, 1.0f, 2.8f});
            renderer.submit(plane_mesh_.get(), xf, &glass_pane_mat_);
        }

        renderer.end_scene(nullptr, w, h);

        // -----------------------------------------------------------------
        // 5. Frame-1 Assertions + Live Stats Logging
        // -----------------------------------------------------------------
        const RenderStats& s = renderer.stats();
        if (!verified_) {
            // 6 pavilion shell + 3 hero cluster + 4 pillars + 1 pyramid + 1 grate + 1 glass + 4 light bulbs = 20
            CORE_ASSERT(s.submitted_submeshes == 20, "Unexpected total submitted submesh count");
            CORE_ASSERT(s.transparent_draws == 1, "Expected 1 translucent glass pane");
            CORE_ASSERT(s.point_light_count == 5, "Expected 5 submitted point lights (3 shadow + 1 fill + 1 culled)");
            CORE_ASSERT(s.point_shadow_draws > 0, "Expected PointShadowPass to render omnidirectional casters");
            CORE_ASSERT(s.shadow_draws == s.point_shadow_draws,
                        "Directional CSM is disabled; all shadow draws should come from PointShadowPass");
            // 3 visible shadow lights * 6 faces * 19 non-blended casters = 342 worst-case unculled draws
            CORE_ASSERT(s.point_shadow_draws < 3u * 6u * 19u,
                        "Expected per-face frustum culling to cull casters outside each cubemap face");
            CORE_ASSERT(s.draw_calls == s.point_shadow_draws + s.opaque_draws + s.transparent_draws,
                        "Total draw calls should equal point shadow + opaque + transparent draws");

            CORE_INFO("PointShadowTestLayer assertions passed! (submitted={}, culled={}, point_shadow_draws={}, opaque={}, transparent={}, point_lights={}, draws={}, tris={})",
                      s.submitted_submeshes, s.culled_submeshes, s.point_shadow_draws,
                      s.opaque_draws, s.transparent_draws, s.point_light_count,
                      s.draw_calls, s.triangle_count);

            last_logged_point_shadow_draws_ = s.point_shadow_draws;
            last_logged_culled_ = s.culled_submeshes;
            verified_ = true;
        }

        CORE_INFO("[PointShadowStats] point_shadow_draws={} | visible={}/{} | culled={} | draws={}",
                  s.point_shadow_draws, s.opaque_draws + s.transparent_draws, s.submitted_submeshes,
                  s.culled_submeshes, s.draw_calls);
        last_logged_point_shadow_draws_ = s.point_shadow_draws;
        last_logged_culled_ = s.culled_submeshes;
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

    static constexpr uint32_t POINT_SHADOW_RES = 1024;

    Camera camera_;
    CameraController camera_controller_;

    std::shared_ptr<Mesh> plane_mesh_;
    std::shared_ptr<Mesh> cube_mesh_;
    std::shared_ptr<Mesh> sphere_mesh_;
    std::shared_ptr<Mesh> cylinder_mesh_;
    std::shared_ptr<Mesh> pyramid_mesh_;

    std::shared_ptr<Texture2D> cutout_grate_tex_;

    Material floor_mat_;
    Material wall_mat_;
    Material beam_mat_;
    Material pedestal_mat_;
    Material hero_sphere_mat_;
    Material floating_cube_mat_;
    Material pillar_mat_;
    Material cutout_grate_mat_;
    Material glass_pane_mat_;
    std::array<Material, 3> light_bulb_mats_;
    Material fill_bulb_mat_;

    float time_{0.0f};
    bool verified_{false};
    uint32_t last_logged_point_shadow_draws_{0};
    uint32_t last_logged_culled_{0};
};
