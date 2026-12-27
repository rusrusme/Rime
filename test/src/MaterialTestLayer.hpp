//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <algorithm>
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
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/SceneRenderer.hpp"
#include "render/ShaderData.hpp"
#include "render/Texture.hpp"

using namespace engine;

class MaterialTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        // -----------------------------------------------------------------
        // 0. Material UBO & Fallback Texture Assertions
        // -----------------------------------------------------------------
        CORE_ASSERT(context.renderer.white_texture().valid(), "White fallback texture invalid");
        CORE_ASSERT(context.renderer.flat_normal_texture().valid(), "Flat normal fallback texture invalid");

        {
            const Material empty_mat{};
            const MaterialUniformData ubo = empty_mat.to_uniform_data();
            CORE_ASSERT(ubo.normal_scale == 0.0f, "Expected normal_scale=0 when normal_map is null");
            CORE_ASSERT(ubo.ao_strength == 0.0f, "Expected ao_strength=0 when ao_map is null");
            CORE_ASSERT(ubo.alpha_cutoff < 0.0f, "Expected negative alpha_cutoff for AlphaMode::Opaque");
        }

        // Camera setup (orbitable with RMB, pan with MMB, zoom with scroll)
        const float aspect = context.window.height() > 0
                                 ? static_cast<float>(context.window.width()) / static_cast<float>(context.window.height())
                                 : 16.0f / 9.0f;
        camera_ = Camera(45.0f, aspect, 0.1f, 100.0f);
        camera_.set_target({0.0f, 0.0f, 0.0f});
        camera_.set_distance(11.5f);
        camera_.orbit(0.0f, -12.0f); // Lower pitch to ~8 deg for a clear front view

        // -----------------------------------------------------------------
        // 1. Primitives & Procedural Textures
        // -----------------------------------------------------------------
        sphere_mesh_ = Mesh::create_sphere(32, 32);
        cube_mesh_   = Mesh::create_cube();
        plane_mesh_  = Mesh::create_plane();

        albedo_checker_tex_ = create_checker_albedo_texture(256);
        mr_checker_tex_     = create_checker_mr_texture(256);
        normal_studs_tex_   = create_stud_normal_texture(256);
        ao_panel_tex_       = create_panel_ao_texture(128);
        emissive_ring_tex_  = create_emissive_ring_texture(256);
        cutout_grate_tex_   = create_cutout_grate_texture(256);

        // Verify mapped material UBO generation
        {
            Material probe{};
            probe.normal_map              = normal_studs_tex_;
            probe.ao_map                  = ao_panel_tex_;
            probe.alpha_mode              = AlphaMode::Mask;
            probe.alpha_cutoff            = 0.5f;
            const MaterialUniformData ubo = probe.to_uniform_data();
            CORE_ASSERT(ubo.normal_scale == 1.0f && ubo.ao_strength == 1.0f && ubo.alpha_cutoff == 0.5f,
                        "Mapped Material::to_uniform_data() mismatch");
        }

        // -----------------------------------------------------------------
        // 2. Materials (Top Row: Fallback-only PBR ramp + pointer dedup)
        // -----------------------------------------------------------------
        glossy_red_mat_ = Material{
            .name              = "GlossyRed",
            .base_color_factor = {0.85f, 0.14f, 0.14f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.12f
        };

        matte_clay_mat_ = Material{
            .name              = "MatteClay",
            .base_color_factor = {0.85f, 0.14f, 0.14f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.92f
        };

        shiny_gold_mat_ = Material{
            .name              = "ShinyGold",
            .base_color_factor = {1.00f, 0.78f, 0.34f, 1.0f},
            .metallic_factor   = 1.0f,
            .roughness_factor  = 0.18f
        };

        rough_copper_mat_ = Material{
            .name              = "RoughCopper",
            .base_color_factor = {0.95f, 0.48f, 0.32f, 1.0f},
            .metallic_factor   = 1.0f,
            .roughness_factor  = 0.65f
        };

        // -----------------------------------------------------------------
        // 3. Materials (Middle Row: Texture slots & shader paths)
        // -----------------------------------------------------------------
        albedo_mr_mat_ = Material{
            .name                   = "AlbedoMR",
            .albedo_map             = albedo_checker_tex_,
            .metallic_roughness_map = mr_checker_tex_,
            .base_color_factor      = {1.0f, 1.0f, 1.0f, 1.0f},
            .metallic_factor        = 1.0f,
            .roughness_factor       = 1.0f
        };

        normal_mapped_mat_ = Material{
            .name              = "NormalStuds",
            .normal_map        = normal_studs_tex_,
            .base_color_factor = {0.35f, 0.62f, 0.92f, 1.0f},
            .metallic_factor   = 0.15f,
            .roughness_factor  = 0.30f,
            .normal_scale      = 1.0f
        };

        ao_mapped_mat_ = Material{
            .name              = "AOPanels",
            .ao_map            = ao_panel_tex_,
            .base_color_factor = {0.90f, 0.90f, 0.94f, 1.0f},
            .metallic_factor   = 0.0f,
            .roughness_factor  = 0.85f,
            .ao_strength       = 1.0f
        };

        emissive_mat_ = Material{
            .name              = "EmissiveGlow",
            .emissive_map      = emissive_ring_tex_,
            .base_color_factor = {0.07f, 0.08f, 0.10f, 1.0f},
            .emissive_factor   = {1.8f, 0.75f, 0.15f},
            .metallic_factor   = 0.2f,
            .roughness_factor  = 0.45f
        };

        // -----------------------------------------------------------------
        // 4. Materials (Bottom Row: Alpha Mask + Culling + Multi-Submesh)
        // -----------------------------------------------------------------
        cutout_single_mat_ = Material{
            .name              = "CutoutSingleSided",
            .albedo_map        = cutout_grate_tex_,
            .base_color_factor = {0.95f, 0.35f, 0.30f, 1.0f},
            .metallic_factor   = 0.1f,
            .roughness_factor  = 0.4f,
            .alpha_cutoff      = 0.5f,
            .alpha_mode        = AlphaMode::Mask,
            .double_sided      = false
        };

        cutout_double_mat_ = Material{
            .name              = "CutoutDoubleSided",
            .albedo_map        = cutout_grate_tex_,
            .base_color_factor = {0.25f, 0.88f, 0.55f, 1.0f},
            .metallic_factor   = 0.1f,
            .roughness_factor  = 0.4f,
            .alpha_cutoff      = 0.5f,
            .alpha_mode        = AlphaMode::Mask,
            .double_sided      = true
        };

        multi_submesh_mesh_ = create_two_submesh_totem();
        CORE_ASSERT(multi_submesh_mesh_->submeshes().size() == 2 && multi_submesh_mesh_->materials().size() == 2,
                    "Expected 2 submeshes and 2 embedded materials");

        CORE_INFO("MaterialTestLayer initialized (use RMB to orbit, MMB to pan, Scroll to zoom)");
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

        auto make_transform = [](const glm::vec3& pos, const float yaw = 0.0f, const float pitch = 0.0f, const float scale = 1.0f) {
            glm::mat4 m(1.0f);
            m = glm::translate(m, pos);
            m = glm::rotate(m, yaw, {0.0f, 1.0f, 0.0f});
            m = glm::rotate(m, pitch, {1.0f, 0.0f, 0.0f});
            m = glm::scale(m, glm::vec3(scale));
            return m;
        };

        // -----------------------------------------------------------------
        // Top Row (y = +2.0): Fallback-only PBR ramp + back-to-back pointer dedup
        // -----------------------------------------------------------------
        renderer.submit(sphere_mesh_.get(), make_transform({-4.2f, 2.0f, 0.0f}, 0.0f, 0.0f, 1.25f), &glossy_red_mat_);
        renderer.submit(sphere_mesh_.get(), make_transform({-2.1f, 2.0f, 0.0f}, 0.0f, 0.0f, 1.25f), &matte_clay_mat_);
        // Back-to-back same Material* -> exercises bind_material() pointer deduplication
        renderer.submit(sphere_mesh_.get(), make_transform({0.0f, 2.0f, 0.0f}, 0.0f, 0.0f, 1.25f), &shiny_gold_mat_);
        renderer.submit(cube_mesh_.get(), make_transform({2.1f, 2.0f, 0.0f}, time_ * 0.6f, 0.35f, 1.05f), &shiny_gold_mat_);
        renderer.submit(sphere_mesh_.get(), make_transform({4.2f, 2.0f, 0.0f}, 0.0f, 0.0f, 1.25f), &rough_copper_mat_);

        // -----------------------------------------------------------------
        // Middle Row (y = 0.0): Texture Map Showcase
        //   [-3.3] Albedo + glTF MetallicRoughness map
        //   [-1.1] Procedural Tangent-Space Normal Map
        //   [+1.1] R8 Ambient Occlusion Map (notice darkened grooves on shadowed faces)
        //   [+3.3] Emissive Map + Emissive Factor (> 1.0 glow on dark cube)
        // -----------------------------------------------------------------
        renderer.submit(cube_mesh_.get(), make_transform({-3.3f, 0.0f, 0.0f}, time_ * 0.55f, 0.30f, 1.25f), &albedo_mr_mat_);
        renderer.submit(sphere_mesh_.get(), make_transform({-1.1f, 0.0f, 0.0f}, time_ * 0.45f, 0.0f, 1.35f), &normal_mapped_mat_);
        renderer.submit(cube_mesh_.get(), make_transform({1.1f, 0.0f, 0.0f}, time_ * 0.50f, 0.30f, 1.25f), &ao_mapped_mat_);
        renderer.submit(cube_mesh_.get(), make_transform({3.3f, 0.0f, 0.0f}, -time_ * 0.50f, 0.30f, 1.25f), &emissive_mat_);

        // -----------------------------------------------------------------
        // Bottom Row (y = -2.0):
        //   [-3.3] Alpha Mask Cutout (single-sided: vanishes when facing away)
        //   [-1.1] Alpha Mask Cutout (double-sided: both sides visible & lit)
        //   [+1.1] Embedded Multi-Submesh Materials (material_override = nullptr)
        //   [+3.3] Same Multi-Submesh with Transient Per-Frame Material Override
        // -----------------------------------------------------------------
        const glm::mat4 cutout_single_xf = make_transform({-3.3f, -2.0f, 0.0f}, time_ * 0.9f, glm::half_pi<float>(), 1.35f);
        const glm::mat4 cutout_double_xf = make_transform({-1.1f, -2.0f, 0.0f}, time_ * 0.9f, glm::half_pi<float>(), 1.35f);
        renderer.submit(plane_mesh_.get(), cutout_single_xf, &cutout_single_mat_);
        renderer.submit(plane_mesh_.get(), cutout_double_xf, &cutout_double_mat_);

        // Uses mesh's own 2 embedded materials (blue base + glowing gold top)
        renderer.submit(multi_submesh_mesh_.get(), make_transform({1.1f, -2.0f, 0.0f}, time_ * 0.65f, 0.0f, 1.0f));

        // Same mesh overridden by a temporary rvalue Material (tests transient_materials_ deque)
        const float pulse = 0.5f + 0.5f * std::sin(time_ * 3.0f);
        renderer.submit(
                        multi_submesh_mesh_.get(),
                        make_transform({3.3f, -2.0f, 0.0f}, time_ * 0.65f, 0.0f, 1.0f),
                        Material{
                            .name              = "TransientPulse",
                            .emissive_map      = emissive_ring_tex_,
                            .base_color_factor = {0.15f, 0.20f, 0.30f, 1.0f},
                            .emissive_factor   = {0.15f, 0.95f * pulse + 0.25f, 1.4f * pulse + 0.3f},
                            .metallic_factor   = 0.8f,
                            .roughness_factor  = 0.25f
                        }
                       );

        renderer.end_scene(nullptr, w, h);
    }

    void on_detach(SystemContext& context) override {}

private:
    static std::shared_ptr<Texture2D> create_checker_albedo_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(size * size * 4);
        const uint32_t cell = size / 6;
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const bool alt   = (((x / cell) + (y / cell)) % 2) == 0;
                const size_t idx = (y * size + x) * 4;
                pixels[idx + 0]  = alt ? 235 : 55;
                pixels[idx + 1]  = alt ? 195 : 65;
                pixels[idx + 2]  = alt ? 110 : 85;
                pixels[idx + 3]  = 255;
            }
        }
        return std::make_shared<Texture2D>(TextureSpec{
                                               .width            = size,
                                               .height           = size,
                                               .format           = TextureFormat::SRGBA8,
                                               .generate_mipmaps = true
                                           }, pixels.data(), pixels.size());
    }

    static std::shared_ptr<Texture2D> create_checker_mr_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(size * size * 4);
        const uint32_t cell = size / 6;
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const bool metallic_tile = (((x / cell) + (y / cell)) % 2) == 0;
                const size_t idx         = (y * size + x) * 4;
                // glTF: G = roughness, B = metallic
                pixels[idx + 0]          = 255;
                pixels[idx + 1]          = metallic_tile ? 30 : 235;
                pixels[idx + 2]          = metallic_tile ? 255 : 0;
                pixels[idx + 3]          = 255;
            }
        }
        return std::make_shared<Texture2D>(TextureSpec{
                                               .width            = size,
                                               .height           = size,
                                               .format           = TextureFormat::RGBA8,
                                               .generate_mipmaps = true
                                           }, pixels.data(), pixels.size());
    }

    static std::shared_ptr<Texture2D> create_stud_normal_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(size * size * 4);
        constexpr float tiles = 6.0f;
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const float u  = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                const float v  = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
                const float lx = (std::fmod(u * tiles, 1.0f) - 0.5f) * 2.0f;
                const float ly = (std::fmod(v * tiles, 1.0f) - 0.5f) * 2.0f;
                const float r2 = lx * lx + ly * ly;

                glm::vec3 n{0.0f, 0.0f, 1.0f};
                if (r2 < 0.55f) {
                    const float nx = lx * 1.15f;
                    const float ny = ly * 1.15f;
                    const float nz = std::sqrt(std::max(1.0f - nx * nx - ny * ny, 0.08f));
                    n              = glm::normalize(glm::vec3(nx, ny, nz));
                }

                const size_t idx = (y * size + x) * 4;
                pixels[idx + 0]  = static_cast<uint8_t>(std::clamp((n.x * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                pixels[idx + 1]  = static_cast<uint8_t>(std::clamp((n.y * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                pixels[idx + 2]  = static_cast<uint8_t>(std::clamp((n.z * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                pixels[idx + 3]  = 255;
            }
        }
        return std::make_shared<Texture2D>(TextureSpec{
                                               .width            = size,
                                               .height           = size,
                                               .format           = TextureFormat::RGBA8,
                                               .generate_mipmaps = true
                                           }, pixels.data(), pixels.size());
    }

    static std::shared_ptr<Texture2D> create_panel_ao_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(size * size);
        constexpr float tiles = 4.0f;
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const float u        = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                const float v        = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
                const float fx       = std::fmod(u * tiles, 1.0f);
                const float fy       = std::fmod(v * tiles, 1.0f);
                const float edge     = std::min({fx, 1.0f - fx, fy, 1.0f - fy});
                const float ao       = std::clamp(edge / 0.22f, 0.05f, 1.0f);
                pixels[y * size + x] = static_cast<uint8_t>(ao * 255.0f);
            }
        }
        return std::make_shared<Texture2D>(TextureSpec{
                                               .width            = size,
                                               .height           = size,
                                               .format           = TextureFormat::R8,
                                               .generate_mipmaps = true
                                           }, pixels.data(), pixels.size());
    }

    static std::shared_ptr<Texture2D> create_emissive_ring_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(size * size * 4, 0);
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size) - 0.5f;
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size) - 0.5f;
                const float r = std::sqrt(u * u + v * v);

                const bool ring  = (r > 0.24f && r < 0.34f);
                const bool cross = (std::abs(u) < 0.035f || std::abs(v) < 0.035f) && r < 0.24f;
                const bool frame = (std::abs(u) > 0.43f || std::abs(v) > 0.43f);

                const uint8_t v_col = (ring || cross || frame) ? 255 : 0;
                const size_t idx    = (y * size + x) * 4;
                pixels[idx + 0]     = v_col;
                pixels[idx + 1]     = v_col;
                pixels[idx + 2]     = v_col;
                pixels[idx + 3]     = 255;
            }
        }
        return std::make_shared<Texture2D>(TextureSpec{
                                               .width            = size,
                                               .height           = size,
                                               .format           = TextureFormat::SRGBA8,
                                               .generate_mipmaps = true
                                           }, pixels.data(), pixels.size());
    }

    static std::shared_ptr<Texture2D> create_cutout_grate_texture(const uint32_t size) {
        std::vector<uint8_t> pixels(size * size * 4);
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);

                const bool border = (u < 0.10f || u > 0.90f || v < 0.10f || v > 0.90f);
                const float cx    = u - 0.5f;
                const float cy    = v - 0.5f;
                const float r     = std::sqrt(cx * cx + cy * cy);
                const bool hub    = r < 0.16f;
                const bool bars   = (std::abs(cx) < 0.055f || std::abs(cy) < 0.055f);

                const bool opaque = border || hub || bars;
                const size_t idx  = (y * size + x) * 4;
                pixels[idx + 0]   = 240;
                pixels[idx + 1]   = 240;
                pixels[idx + 2]   = 240;
                pixels[idx + 3]   = opaque ? 255 : 0;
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

    // Builds a 2-submesh totem (bottom pedestal = mat 0, top block = mat 1)
    std::shared_ptr<Mesh> create_two_submesh_totem() const {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<Submesh> submeshes;

        auto append_box = [&](const glm::vec3& center, const glm::vec3& half_extents, const uint32_t material_index) {
            const auto first_index   = static_cast<uint32_t>(indices.size());
            const auto vertex_offset = static_cast<int32_t>(vertices.size());

            auto add_face = [&](const glm::vec3& p0, const glm::vec3& p1,
                                const glm::vec3& p2, const glm::vec3& p3,
                                const glm::vec3& n, const glm::vec4& t) {
                const auto base = static_cast<uint32_t>(vertices.size() - static_cast<size_t>(vertex_offset));
                vertices.push_back({.position = p0, .normal = n, .uv = {0, 0}, .tangent = t});
                vertices.push_back({.position = p1, .normal = n, .uv = {1, 0}, .tangent = t});
                vertices.push_back({.position = p2, .normal = n, .uv = {1, 1}, .tangent = t});
                vertices.push_back({.position = p3, .normal = n, .uv = {0, 1}, .tangent = t});
                indices.insert(indices.end(), {base, base + 1, base + 2, base + 2, base + 3, base});
            };

            const glm::vec3 mn = center - half_extents;
            const glm::vec3 mx = center + half_extents;

            add_face({mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}, {0, 0, 1}, {1, 0, 0, 1});
            add_face({mx.x, mn.y, mn.z}, {mn.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {0, 0, -1}, {-1, 0, 0, 1});
            add_face({mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}, {0, 1, 0}, {1, 0, 0, 1});
            add_face({mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z}, {0, -1, 0}, {1, 0, 0, 1});
            add_face({mx.x, mn.y, mx.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {1, 0, 0}, {0, 0, -1, 1});
            add_face({mn.x, mn.y, mn.z}, {mn.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mn.x, mx.y, mn.z}, {-1, 0, 0}, {0, 0, 1, 1});

            submeshes.push_back(Submesh{
                                    .index_count    = static_cast<uint32_t>(indices.size()) - first_index,
                                    .first_index    = first_index,
                                    .vertex_offset  = vertex_offset,
                                    .material_index = material_index,
                                    .bounds         = {.min = mn, .max = mx}
                                });
        };

        append_box({0.0f, -0.35f, 0.0f}, {0.55f, 0.30f, 0.55f}, 0);
        append_box({0.0f, 0.30f, 0.0f}, {0.35f, 0.35f, 0.35f}, 1);

        std::vector<Material> materials = {
            Material{
                .name              = "TotemBase",
                .base_color_factor = {0.20f, 0.38f, 0.78f, 1.0f},
                .metallic_factor   = 0.1f,
                .roughness_factor  = 0.7f
            },
            Material{
                .name              = "TotemCrown",
                .emissive_map      = emissive_ring_tex_,
                .base_color_factor = {0.98f, 0.76f, 0.28f, 1.0f},
                .emissive_factor   = {0.65f, 0.35f, 0.05f},
                .metallic_factor   = 1.0f,
                .roughness_factor  = 0.2f
            }
        };

        return std::make_shared<Mesh>(vertices, indices, std::move(submeshes), std::move(materials));
    }

    Camera camera_;
    CameraController camera_controller_;

    std::shared_ptr<Mesh> sphere_mesh_;
    std::shared_ptr<Mesh> cube_mesh_;
    std::shared_ptr<Mesh> plane_mesh_;
    std::shared_ptr<Mesh> multi_submesh_mesh_;

    std::shared_ptr<Texture2D> albedo_checker_tex_;
    std::shared_ptr<Texture2D> mr_checker_tex_;
    std::shared_ptr<Texture2D> normal_studs_tex_;
    std::shared_ptr<Texture2D> ao_panel_tex_;
    std::shared_ptr<Texture2D> emissive_ring_tex_;
    std::shared_ptr<Texture2D> cutout_grate_tex_;

    Material glossy_red_mat_;
    Material matte_clay_mat_;
    Material shiny_gold_mat_;
    Material rough_copper_mat_;
    Material albedo_mr_mat_;
    Material normal_mapped_mat_;
    Material ao_mapped_mat_;
    Material emissive_mat_;
    Material cutout_single_mat_;
    Material cutout_double_mat_;

    float time_{0.0f};
};
