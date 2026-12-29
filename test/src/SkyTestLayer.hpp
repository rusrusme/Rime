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
#include "render/RenderTypes.hpp"
#include "render/SceneRenderer.hpp"
#include "render/ShaderData.hpp"
#include "render/Texture.hpp"
#include "render/TextureCube.hpp"

using namespace engine;

class SkyTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        const float aspect = context.window.height() > 0
                             ? static_cast<float>(context.window.width()) / static_cast<float>(context.window.height())
                             : 16.0f / 9.0f;

        // Low horizon-facing vantage so the sun disk, sphere IBL grid, and receding foggy pillars are all framed
        camera_ = Camera(50.0f, aspect, 0.2f, 1200.0f);
        camera_.set_target({0.0f, 1.8f, -6.0f});
        camera_.set_distance(15.5f);
        camera_.orbit(0.0f, -15.0f);

        // -----------------------------------------------------------------
        // 0. Bake a Procedural HDR Equirectangular Map -> TextureCube via Compute
        // -----------------------------------------------------------------
        {
            const Texture2D equirect = create_procedural_hdri_equirect(512, 256);
            CORE_ASSERT(equirect.valid(), "Procedural HDR equirectangular texture failed to allocate");

            hdri_cubemap_ = context.renderer.create_cubemap_from_equirectangular(equirect, HDRI_CUBE_SIZE);
            CORE_ASSERT(hdri_cubemap_ != nullptr && hdri_cubemap_->valid(),
                        "Equirectangular -> TextureCube compute bake failed");
            CORE_ASSERT(hdri_cubemap_->size() == HDRI_CUBE_SIZE && hdri_cubemap_->mip_levels() == 10,
                        "Baked HDRI TextureCube dimensions or mip chain count mismatch");

            CORE_INFO("Baked {}x{} HDRI TextureCube ({} mips) via equirect_to_cubemap compute shader",
                      hdri_cubemap_->size(), hdri_cubemap_->size(), hdri_cubemap_->mip_levels());
        }

        // Configure renderer: CSM + 4x MSAA + ACES + Bloom + Procedural Sky + Sky-Matched Exp2 Fog
        context.renderer.set_settings(SceneRenderSettings{
            .clear_color     = {0.05f, 0.06f, 0.08f, 1.0f},
            .frustum_culling = true,
            .wireframe       = false,
            .shadows         = {
                .enabled        = true,
                .resolution     = 2048,
                .max_distance   = 250.0f,
                .split_lambda   = 0.72f,
                .depth_bias     = 0.0005f,
                .normal_bias    = 1.5f,
                .caster_padding = 200.0f,
                .debug_cascades = false
            },
            .post_process = {
                .msaa_samples        = 4,
                .tonemap             = ToneMapMode::ACES,
                .exposure            = 1.0f,
                .gamma               = 2.2f,
                .bloom_enabled       = true,
                .bloom_threshold     = 1.0f,
                .bloom_soft_knee     = 0.5f,
                .bloom_intensity     = 0.25f,
                .bloom_filter_radius = 0.004f
            },
            .sky = procedural_sky_settings(),
            .fog = {
                .mode      = FogMode::Exp2,
                .color     = {0.48f, 0.66f, 0.88f},
                .density   = 0.0038f,
                .start     = 40.0f,
                .end       = 450.0f,
                .match_sky = true
            }
        });

        // -----------------------------------------------------------------
        // 1. Primitives & Materials
        // -----------------------------------------------------------------
        plane_mesh_ = Mesh::create_plane();
        cube_mesh_ = Mesh::create_cube();
        sphere_mesh_ = Mesh::create_sphere(36, 36);

        floor_mat_ = Material{
            .name              = "RunwaySlate",
            .base_color_factor = {0.28f, 0.30f, 0.32f, 1.0f},
            .metallic_factor   = 0.05f,
            .roughness_factor  = 0.72f
        };

        pillar_mat_ = Material{
            .name              = "FogPillar",
            .base_color_factor = {0.42f, 0.44f, 0.48f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.80f
        };

        glass_mat_ = Material{
            .name              = "SkyGlassPane",
            .base_color_factor = {0.55f, 0.82f, 1.00f, 0.32f},
            .metallic_factor   = 0.10f,
            .roughness_factor  = 0.08f,
            .alpha_mode        = AlphaMode::Blend,
            .double_sided      = true
        };

        // 5 metallic spheres (chrome -> brushed rough) + 5 dielectric spheres (glossy -> matte)
        constexpr std::array<float, SPHERE_COLS> roughness_steps = {0.05f, 0.25f, 0.45f, 0.70f, 0.95f};
        for (size_t i = 0; i < SPHERE_COLS; ++i) {
            metal_mats_[i] = Material{
                .name              = "MetalRough_" + std::to_string(i),
                .base_color_factor = {0.92f, 0.90f, 0.86f, 1.0f},
                .metallic_factor   = 1.0f,
                .roughness_factor  = roughness_steps[i]
            };

            dielectric_mats_[i] = Material{
                .name              = "DielectricRough_" + std::to_string(i),
                .base_color_factor = {0.72f, 0.22f, 0.18f, 1.0f},
                .metallic_factor   = 0.0f,
                .roughness_factor  = roughness_steps[i]
            };
        }

        CORE_INFO("SkyTestLayer initialized (auto_cycle={} every {:.0f}s | RMB orbit, MMB pan, Scroll zoom)",
                  AUTO_CYCLE_MODES, CYCLE_INTERVAL);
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

        // Select sky mode (cycles Procedural <-> Cubemap every CYCLE_INTERVAL seconds)
        const bool use_cubemap = AUTO_CYCLE_MODES
                                 ? (static_cast<int>(time_ / CYCLE_INTERVAL) % 2 == 1)
                                 : (INITIAL_MODE == SkyMode::Cubemap);

        if (use_cubemap != last_used_cubemap_) {
            CORE_INFO("[SkyTestLayer] Active sky mode: {}",
                      use_cubemap ? "SkyMode::Cubemap (Baked HDRI + Mip IBL)"
                      : "SkyMode::Procedural (Rayleigh/Mie + Animated Sun + Sky Fog)");
            last_used_cubemap_ = use_cubemap;
        }

        if (use_cubemap) {
            renderer.set_sky(SkySettings{
                .mode          = SkyMode::Cubemap,
                .cubemap       = hdri_cubemap_,
                .intensity     = 1.0f,
                .ibl_intensity = 1.0f
            });
            renderer.set_fog(FogSettings{
                .mode      = FogMode::Exp2,
                .density   = 0.0028f,
                .match_sky = true
            });
            // Align directional sun with the golden HDRI lobe inside the baked cubemap
            renderer.set_directional_light(DirectionalLight{
                .direction    = glm::normalize(glm::vec3(-0.55f, 0.28f, -0.78f)),
                .color        = {1.00f, 0.80f, 0.52f},
                .intensity    = 3.0f,
                .cast_shadows = true
            });
            renderer.set_ambient_light({0.18f, 0.22f, 0.30f}, 0.05f);
        }
        else {
            // Animate sun elevation smoothly between golden low horizon (0.04) and crisp daylight (0.42)
            const float sun_phase = 0.5f + 0.5f * std::sin(time_ * 0.45f - 0.8f);
            const float sun_y = glm::mix(0.04f, 0.42f, sun_phase);
            const float sun_x = std::sin(time_ * 0.22f) * 0.38f;
            const glm::vec3 sun_dir = glm::normalize(glm::vec3(sun_x, sun_y, -0.92f));
            const glm::vec3 sun_col = glm::mix(glm::vec3(1.00f, 0.56f, 0.26f), glm::vec3(1.00f, 0.96f, 0.90f), sun_phase);

            renderer.set_sky(procedural_sky_settings());
            renderer.set_fog(FogSettings{
                .mode      = FogMode::Exp2,
                .density   = 0.0038f,
                .match_sky = true
            });
            renderer.set_directional_light(DirectionalLight{
                .direction    = sun_dir,
                .color        = sun_col,
                .intensity    = glm::mix(1.8f, 3.2f, sun_phase),
                .cast_shadows = true
            });
            renderer.set_ambient_light({0.45f, 0.55f, 0.72f}, 0.04f);
        }

        // -----------------------------------------------------------------
        // 1. Long Ground Plane (z in [-560, +40])
        // -----------------------------------------------------------------
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 0.0f, -260.0f});
            xf = glm::scale(xf, {120.0f, 1.0f, 600.0f});
            renderer.submit(plane_mesh_.get(), xf, &floor_mat_);
        }

        // -----------------------------------------------------------------
        // 2. PBR IBL Showcase: 5 Metallic + 5 Dielectric Spheres (Roughness 0.05 -> 0.95)
        // -----------------------------------------------------------------
        for (size_t i = 0; i < SPHERE_COLS; ++i) {
            const float x = -4.8f + static_cast<float>(i) * 2.4f;

            // Back/upper row: Metallic = 1.0 (verify sharp mirror sky/HDRI -> rough blurry IBL)
            glm::mat4 m_xf(1.0f);
            m_xf = glm::translate(m_xf, {x, 2.2f, -4.5f});
            m_xf = glm::scale(m_xf, glm::vec3(1.65f));
            renderer.submit(sphere_mesh_.get(), m_xf, &metal_mats_[i]);

            // Front/lower row: Dielectric (verify hemisphere sky-top / ground-bounce ambient + Fresnel)
            glm::mat4 d_xf(1.0f);
            d_xf = glm::translate(d_xf, {x, 0.95f, -1.8f});
            d_xf = glm::scale(d_xf, glm::vec3(1.45f));
            renderer.submit(sphere_mesh_.get(), d_xf, &dielectric_mats_[i]);
        }

        // -----------------------------------------------------------------
        // 3. Translucent Glass Pane (verifies sky pass renders before transparent pass)
        // -----------------------------------------------------------------
        {
            glm::mat4 xf(1.0f);
            xf = glm::translate(xf, {0.0f, 3.8f, -9.0f});
            xf = glm::rotate(xf, glm::half_pi<float>(), {1.0f, 0.0f, 0.0f});
            xf = glm::scale(xf, {9.5f, 1.0f, 2.8f});
            renderer.submit(plane_mesh_.get(), xf, &glass_mat_);
        }

        // -----------------------------------------------------------------
        // 4. Receding Fog Pillars (14 pairs from z = -28 to z = -496)
        // -----------------------------------------------------------------
        for (uint32_t i = 0; i < PILLAR_PAIRS; ++i) {
            const float z = -28.0f - static_cast<float>(i) * 36.0f;
            const float h_scale = 14.0f + static_cast<float>(i % 3) * 4.5f;

            glm::mat4 left_xf(1.0f);
            left_xf = glm::translate(left_xf, {-14.0f, h_scale * 0.5f, z});
            left_xf = glm::scale(left_xf, {3.0f, h_scale, 3.0f});
            renderer.submit(cube_mesh_.get(), left_xf, &pillar_mat_);

            glm::mat4 right_xf(1.0f);
            right_xf = glm::translate(right_xf, {14.0f, h_scale * 0.5f, z});
            right_xf = glm::scale(right_xf, {3.0f, h_scale, 3.0f});
            renderer.submit(cube_mesh_.get(), right_xf, &pillar_mat_);
        }

        renderer.end_scene(nullptr, w, h);

        // -----------------------------------------------------------------
        // 5. Frame-1 Assertions
        // -----------------------------------------------------------------
        if (!verified_) {
            const RenderStats& s = renderer.stats();
            // 1 floor + 10 spheres + 1 glass + 28 pillars = 40
            CORE_ASSERT(s.submitted_submeshes == 40, "Unexpected total submitted submesh count");
            CORE_ASSERT(s.transparent_draws == 1, "Expected 1 translucent glass pane");
            CORE_ASSERT(s.shadow_draws > 0, "Expected directional shadow pass draws");
            CORE_ASSERT(renderer.hdr_framebuffer() != nullptr && renderer.hdr_framebuffer()->valid(),
                        "HDR framebuffer must be allocated after end_scene()");

            CORE_INFO("SkyTestLayer assertions passed! (submitted={}, visible={}, shadow_draws={}, hdr={}x{})",
                      s.submitted_submeshes, s.opaque_draws + s.transparent_draws, s.shadow_draws,
                      renderer.hdr_framebuffer()->width(), renderer.hdr_framebuffer()->height());
            verified_ = true;
        }
    }

    void on_detach(SystemContext& context) override {
        hdri_cubemap_.reset();
        context.renderer.set_settings(SceneRenderSettings{});
    }

private:
    static SkySettings procedural_sky_settings() {
        return SkySettings{
            .mode               = SkyMode::Procedural,
            .zenith_color       = {0.07f, 0.22f, 0.62f},
            .horizon_color      = {0.50f, 0.68f, 0.90f},
            .ground_color       = {0.14f, 0.12f, 0.10f},
            .horizon_falloff    = 0.65f,
            .intensity          = 1.0f,
            .ibl_intensity      = 0.85f,
            .sun_disk_size      = 1.1f,
            .sun_disk_intensity = 38.0f
        };
    }

    // Generates a rich floating-point HDR equirectangular dome (twilight gradient + studio HDR light lobes)
    static Texture2D create_procedural_hdri_equirect(const uint32_t width, const uint32_t height) {
        std::vector<float> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);

        const glm::vec3 sun_lobe = glm::normalize(glm::vec3(-0.55f, 0.28f, -0.78f));
        const glm::vec3 cool_lobe = glm::normalize(glm::vec3(0.72f, 0.52f, 0.45f));
        const glm::vec3 rim_lobe = glm::normalize(glm::vec3(-0.62f, 0.44f, 0.65f));

        for (uint32_t y = 0; y < height; ++y) {
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
            const float theta = (v - 0.5f) * glm::pi<float>();
            const float cos_t = std::cos(theta);
            const float sin_t = std::sin(theta);

            for (uint32_t x = 0; x < width; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
                const float phi = (u - 0.5f) * glm::two_pi<float>();

                const glm::vec3 d{cos_t * std::cos(phi), sin_t, cos_t * std::sin(phi)};

                glm::vec3 color{0.0f};
                if (d.y >= 0.0f) {
                    const float ht = std::pow(1.0f - d.y, 3.2f);
                    color = glm::mix(glm::vec3(0.05f, 0.09f, 0.24f), glm::vec3(0.92f, 0.46f, 0.22f), ht);
                }
                else {
                    const float gt = glm::clamp(-d.y * 3.0f, 0.0f, 1.0f);
                    const float ring = 0.5f + 0.5f * std::sin(d.y * 45.0f);
                    const glm::vec3 ground = glm::vec3(0.06f, 0.07f, 0.09f) * (0.85f + 0.30f * ring);
                    color = glm::mix(glm::vec3(0.45f, 0.25f, 0.14f), ground, gt);
                }

                // Bright HDR light lobes to exercise both HDR bloom and metallic IBL reflections
                const float sun_dot = std::max(glm::dot(d, sun_lobe), 0.0f);
                const float cool_dot = std::max(glm::dot(d, cool_lobe), 0.0f);
                const float rim_dot = std::max(glm::dot(d, rim_lobe), 0.0f);

                color += glm::vec3(1.00f, 0.72f, 0.36f) * (std::pow(sun_dot, 220.0f) * 26.0f + std::pow(sun_dot, 10.0f) * 0.9f);
                color += glm::vec3(0.28f, 0.72f, 1.00f) * (std::pow(cool_dot, 48.0f) * 6.5f);
                color += glm::vec3(0.88f, 0.30f, 0.92f) * (std::pow(rim_dot, 54.0f) * 4.5f);

                const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
                pixels[idx + 0] = color.r;
                pixels[idx + 1] = color.g;
                pixels[idx + 2] = color.b;
                pixels[idx + 3] = 1.0f;
            }
        }

        TextureSpec spec{};
        spec.width = width;
        spec.height = height;
        spec.format = TextureFormat::RGBA16F;
        spec.min_filter = TextureFilter::Linear;
        spec.mag_filter = TextureFilter::Linear;
        spec.wrap_s = TextureWrap::Repeat;
        spec.wrap_t = TextureWrap::ClampToEdge;
        spec.generate_mipmaps = false;

        return Texture2D(spec, pixels.data(), pixels.size() * sizeof(float));
    }

    static constexpr uint32_t HDRI_CUBE_SIZE = 512;
    static constexpr size_t SPHERE_COLS = 5;
    static constexpr uint32_t PILLAR_PAIRS = 14;
    static constexpr bool AUTO_CYCLE_MODES = true;
    static constexpr float CYCLE_INTERVAL = 7.0f;
    static constexpr SkyMode INITIAL_MODE = SkyMode::Procedural;

    Camera camera_;
    CameraController camera_controller_;

    std::shared_ptr<Mesh> plane_mesh_;
    std::shared_ptr<Mesh> cube_mesh_;
    std::shared_ptr<Mesh> sphere_mesh_;
    std::shared_ptr<TextureCube> hdri_cubemap_;

    Material floor_mat_;
    Material pillar_mat_;
    Material glass_mat_;
    std::array<Material, SPHERE_COLS> metal_mats_;
    std::array<Material, SPHERE_COLS> dielectric_mats_;

    float time_{0.0f};
    bool verified_{false};
    bool last_used_cubemap_{true}; // Forces initial mode log on frame 1
};
