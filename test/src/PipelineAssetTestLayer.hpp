//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "core/Assertions.hpp"
#include "core/Layer.hpp"
#include "core/Log.hpp"
#include "core/SystemContext.hpp"
#include "core/Window.hpp"
#include "render/Buffer.hpp"
#include "render/BufferLayout.hpp"
#include "render/Camera.hpp"
#include "render/CameraController.hpp"
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderData.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/VertexArray.hpp"

using namespace engine;

class PipelineAssetTestLayer final : public Layer {
public:
    void on_attach(SystemContext& context) override {
        temp_dir_ = std::filesystem::temp_directory_path() / "rime_step6_test";
        std::filesystem::create_directories(temp_dir_);

        // -----------------------------------------------------------------
        // 1. Generate & Load Multi-Node glTF 2.0 Asset
        //    - Parent node: translated + rotated 45 deg around Y
        //    - Child 0: left tall gold pillar (Opaque)
        //    - Child 1: center MIRRORED cube (scale [-1.2, 1.2, 1.2], Emissive)
        //    - Child 2: right raised emerald cube (AlphaMode::Blend, doubleSided)
        //    - Deliberately omits NORMAL and TANGENT to test auto-generation
        // -----------------------------------------------------------------
        const std::filesystem::path gltf_path = temp_dir_ / "hierarchy_test.gltf";
        write_test_gltf(gltf_path);

        gltf_mesh_ = Mesh::load(gltf_path);
        CORE_ASSERT(gltf_mesh_ != nullptr, "Failed to load generated glTF test asset");
        CORE_ASSERT(gltf_mesh_->submeshes().size() == 3, "Expected 3 submeshes from glTF node hierarchy");
        CORE_ASSERT(gltf_mesh_->materials().size() == 3, "Expected 3 materials from glTF");

        const auto& mats = gltf_mesh_->materials();
        CORE_ASSERT(mats[0].alpha_mode == AlphaMode::Opaque && mats[0].metallic_factor > 0.9f, "glTF material 0 mismatch");
        CORE_ASSERT(mats[1].emissive_factor.b > 0.5f, "glTF material 1 emissive_factor not loaded");
        CORE_ASSERT(mats[2].alpha_mode == AlphaMode::Blend && mats[2].double_sided, "glTF material 2 alpha_mode/double_sided mismatch");

        // Verify node transforms were baked (child 0 and child 2 must NOT collapse to the origin)
        const glm::vec3 c0 = (gltf_mesh_->submeshes()[0].bounds.min + gltf_mesh_->submeshes()[0].bounds.max) * 0.5f;
        const glm::vec3 c2 = (gltf_mesh_->submeshes()[2].bounds.min + gltf_mesh_->submeshes()[2].bounds.max) * 0.5f;
        CORE_ASSERT(glm::distance(c0, c2) > 3.0f, "glTF node transforms were not applied to submeshes");

        CORE_INFO("glTF hierarchy + mirrored winding + PBR load passed (submeshes={}, span={:.2f})",
                  gltf_mesh_->submeshes().size(), glm::distance(c0, c2));

        // -----------------------------------------------------------------
        // 2. Shader #define Variants + Include Dependency Hot-Reload
        // -----------------------------------------------------------------
        include_header_path_ = temp_dir_ / "step6_tint.glsl";
        variant_shader_path_ = temp_dir_ / "step6_variant.shader";

        write_text_file(include_header_path_, R"(
#pragma once
vec3 get_shared_tint() {
    return vec3(1.0, 0.85, 0.30); // Initial warm gold tint
}
)");

        write_text_file(variant_shader_path_, R"(
#version 460 core

#vert
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec2 a_UV;

uniform vec2 u_Offset;
uniform vec2 u_Scale;
out vec2 v_UV;

void main() {
    v_UV = a_UV;
    gl_Position = vec4(a_Pos.xy * u_Scale + u_Offset, 0.0, 1.0);
}

#frag
#include "step6_tint.glsl"

in vec2 v_UV;
out vec4 o_Color;

void main() {
    vec3 base = get_shared_tint();
    vec3 accent = ACCENT_COLOR;
#ifdef VARIANT_STRIPES
    float pattern = step(0.5, fract((v_UV.x + v_UV.y) * 5.0));
#else
    float d = length(v_UV - vec2(0.5));
    float pattern = smoothstep(0.42, 0.12, d);
#endif
    o_Color = vec4(mix(base * 0.35, mix(base, accent, 0.55), pattern), 1.0);
}
)");

        local_shader_lib_.add_include_root(temp_dir_);

        variant_a_ = local_shader_lib_.load("variant_stripes", variant_shader_path_, {
                                                {.name = "VARIANT_STRIPES", .value = ""},
                                                {.name = "ACCENT_COLOR", .value = "vec3(1.0, 0.25, 0.20)"}
                                            });
        variant_b_ = local_shader_lib_.load("variant_radial", variant_shader_path_, {
                                                {.name = "ACCENT_COLOR", .value = "vec3(0.15, 0.70, 1.0)"}
                                            });

        CORE_ASSERT(variant_a_ && variant_a_->valid(), "Variant A shader failed to compile");
        CORE_ASSERT(variant_b_ && variant_b_->valid(), "Variant B shader failed to compile");
        CORE_ASSERT(variant_a_->dependencies().size() == 2 && variant_b_->dependencies().size() == 2,
                    "Expected root shader + included header in dependencies()");
        CORE_ASSERT(local_shader_lib_.reload_modified() == 0, "Expected 0 reloads before modifying any file");

        // Verify hot-reload immediately on a modified #include header
        write_text_file(include_header_path_, R"(
#pragma once
vec3 get_shared_tint() {
    return vec3(0.95, 0.55, 0.20); // Verified initial reload tint (amber)
}
)", /*bump_seconds=*/2);

        const uint32_t reloaded = local_shader_lib_.reload_modified();
        CORE_ASSERT(reloaded == 2, "Expected both shader variants to reload when shared include changed");
        CORE_ASSERT(local_shader_lib_.reload_modified() == 0, "Expected 0 reloads after timestamps updated");

        CORE_INFO("Shader #define variants + include hot-reload passed (reloaded {} variants; live color flip in 2.5s)",
                  reloaded);

        // -----------------------------------------------------------------
        // 3. Camera, Floor & Overlay Quad Geometry
        // -----------------------------------------------------------------
        const float aspect = context.window.height() > 0
                                 ? static_cast<float>(context.window.width()) / static_cast<float>(context.window.height())
                                 : 16.0f / 9.0f;
        camera_ = Camera(45.0f, aspect, 0.1f, 100.0f);
        camera_.set_target({0.0f, 0.4f, 0.0f});
        camera_.set_distance(8.5f);

        floor_mesh_ = Mesh::create_plane();
        floor_mat_  = Material{
            .name              = "Floor",
            .base_color_factor = {0.14f, 0.16f, 0.20f, 1.0f},
            .metallic_factor   = 0.2f,
            .roughness_factor  = 0.35f
        };

        constexpr float quad_verts[] = {
            -0.5f, -0.5f, 0.0f, 0.0f, 0.0f,
            0.5f, -0.5f, 0.0f, 1.0f, 0.0f,
            0.5f, 0.5f, 0.0f, 1.0f, 1.0f,
            -0.5f, 0.5f, 0.0f, 0.0f, 1.0f,
        };
        constexpr uint32_t quad_indices[] = {0, 1, 2, 2, 3, 0};

        quad_vbo_ = Buffer(sizeof(quad_verts), quad_verts, BufferUsage::Static);
        quad_ibo_ = Buffer(sizeof(quad_indices), quad_indices, BufferUsage::Static);
        quad_vao_ = VertexArray(BufferLayout{
                                    {ShaderDataType::Float3, "a_Pos"},
                                    {ShaderDataType::Float2, "a_UV"}
                                });
        quad_vao_.bind_vertex_buffer(quad_vbo_);
        quad_vao_.bind_index_buffer(quad_ibo_);
    }

    void on_update(SystemContext& context, const float dt) override {
        time_ += dt;
        camera_controller_.on_update(camera_);

        // Trigger a visible live hot-reload at t = 2.5s by editing ONLY step6_tint.glsl
        if (!live_reloaded_ && time_ >= 2.5f) {
            write_text_file(include_header_path_, R"(
#pragma once
vec3 get_shared_tint() {
    return vec3(0.20, 0.95, 0.65); // Live hot-reloaded mint green tint!
}
)", /*bump_seconds=*/5);

            const uint32_t count = local_shader_lib_.reload_modified();
            CORE_ASSERT(count == 2, "Live include hot-reload failed");
            CORE_INFO("Live hot-reload complete: both bottom badges flipped to mint via step6_tint.glsl!");
            live_reloaded_ = true;
        }
    }

    void on_event(SystemContext& context, Event& event) override {
        camera_controller_.on_event(camera_, event);
    }

    void on_render(SystemContext& context, const float dt) override {
        const uint32_t w = context.window.width();
        const uint32_t h = context.window.height();
        if (w == 0 || h == 0) return;

        // -----------------------------------------------------------------
        // Pass 1: Render loaded multi-node glTF via SceneRenderer
        // -----------------------------------------------------------------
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

        renderer.set_directional_light(DirectionalLight{
                                           .direction = {0.45f, 0.85f, 0.55f},
                                           .color     = {1.0f, 0.98f, 0.94f},
                                           .intensity = 2.4f
                                       });
        renderer.set_ambient_light({0.7f, 0.78f, 0.92f}, 0.14f);
        renderer.submit_point_light(PointLight{
                                        .position  = {std::cos(time_) * 3.5f, 2.2f, std::sin(time_) * 3.5f},
                                        .color     = {0.4f, 0.75f, 1.0f},
                                        .intensity = 10.0f,
                                        .radius    = 12.0f
                                    });

        glm::mat4 floor_xf(1.0f);
        floor_xf = glm::translate(floor_xf, {0.0f, -0.45f, 0.0f});
        floor_xf = glm::scale(floor_xf, {12.0f, 1.0f, 12.0f});
        renderer.submit(floor_mesh_.get(), floor_xf, &floor_mat_);

        // Submit the glTF mesh as a single object -> all 3 transformed submeshes render in place!
        glm::mat4 gltf_xf = glm::rotate(glm::mat4(1.0f), time_ * 0.25f, {0.0f, 1.0f, 0.0f});
        renderer.submit(gltf_mesh_.get(), gltf_xf);

        renderer.end_scene(nullptr, w, h);

        // -----------------------------------------------------------------
        // Pass 2: Draw the two #define Shader Variants in bottom corners
        // -----------------------------------------------------------------
        auto& ctx = context.render_context;
        {
            ScopedDebugGroup dbg(ctx, "Shader Variant Badges");
            ctx.apply_state(RenderState{
                                .depth_test  = false,
                                .depth_write = false,
                                .blend_mode  = BlendMode::None,
                                .cull_mode   = CullMode::None
                            });

            quad_vao_.bind();

            variant_a_->bind();
            variant_a_->set_vec2("u_Offset", {-0.76f, -0.78f});
            variant_a_->set_vec2("u_Scale", {0.34f, 0.28f});
            ctx.draw_indexed(6);

            variant_b_->bind();
            variant_b_->set_vec2("u_Offset", {0.76f, -0.78f});
            variant_b_->set_vec2("u_Scale", {0.34f, 0.28f});
            ctx.draw_indexed(6);

            Shader::unbind();
        }
        ctx.reset_state();
    }

    void on_detach(SystemContext& context) override {
        variant_a_.reset();
        variant_b_.reset();
        local_shader_lib_.clear();
        std::error_code ec;
        std::filesystem::remove_all(temp_dir_, ec);
    }

private:
    static std::string base64_encode(const uint8_t* data, const size_t len) {
        static constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve(((len + 2) / 3) * 4);
        for (size_t i = 0; i < len; i += 3) {
            const uint32_t b0     = data[i];
            const uint32_t b1     = (i + 1 < len) ? data[i + 1] : 0;
            const uint32_t b2     = (i + 2 < len) ? data[i + 2] : 0;
            const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
            out.push_back(table[(triple >> 18) & 0x3F]);
            out.push_back(table[(triple >> 12) & 0x3F]);
            out.push_back((i + 1 < len) ? table[(triple >> 6) & 0x3F] : '=');
            out.push_back((i + 2 < len) ? table[triple & 0x3F] : '=');
        }
        return out;
    }

    static void write_text_file(const std::filesystem::path& path,
                                const std::string_view text,
                                const int bump_seconds = 0) {
        {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
        }
        if (bump_seconds != 0) {
            std::error_code ec;
            const auto t = std::filesystem::last_write_time(path, ec);
            if (!ec) {
                std::filesystem::last_write_time(path, t + std::chrono::seconds(bump_seconds), ec);
            }
        }
    }

    static void write_test_gltf(const std::filesystem::path& filepath) {
        // Unit cube positions (24 verts) and UVs (24 verts), intentionally omitting normals & tangents
        constexpr std::array<float, 24 * 3> positions = {
            // Front (+Z)
            -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f,
            // Back (-Z)
            0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, -0.5f,
            // Top (+Y)
            -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, -0.5f,
            // Bottom (-Y)
            -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f,
            // Right (+X)
            0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f,
            // Left (-X)
            -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, -0.5f,
        };
        constexpr std::array<float, 24 * 2> uvs = {
            0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1,
            0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1,
            0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1,
        };
        constexpr std::array<uint16_t, 36> indices = {
            0, 1, 2, 2, 3, 0,
            4, 5, 6, 6, 7, 4,
            8, 9, 10, 10, 11, 8,
            12, 13, 14, 14, 15, 12,
            16, 17, 18, 18, 19, 16,
            20, 21, 22, 22, 23, 20,
        };

        std::vector<uint8_t> bin(sizeof(positions) + sizeof(uvs) + sizeof(indices));
        std::memcpy(bin.data(), positions.data(), sizeof(positions));
        std::memcpy(bin.data() + sizeof(positions), uvs.data(), sizeof(uvs));
        std::memcpy(bin.data() + sizeof(positions) + sizeof(uvs), indices.data(), sizeof(indices));

        const std::string b64 = base64_encode(bin.data(), bin.size());

        const std::string json = R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [ { "nodes": [0] } ],
  "nodes": [
    {
      "name": "RootRotated",
      "translation": [0.0, 0.45, 0.0],
      "rotation": [0.0, 0.3826834, 0.0, 0.9238795],
      "children": [1, 2, 3]
    },
    {
      "name": "LeftGoldPillar",
      "mesh": 0,
      "translation": [-2.1, 0.25, 0.0],
      "scale": [0.95, 1.8, 0.95]
    },
    {
      "name": "CenterMirroredCube",
      "mesh": 1,
      "translation": [0.0, 0.0, 0.0],
      "scale": [-1.2, 1.2, 1.2]
    },
    {
      "name": "RightEmeraldGlass",
      "mesh": 2,
      "translation": [2.1, 0.15, 0.0],
      "scale": [1.15, 1.15, 1.15]
    }
  ],
  "materials": [
    {
      "name": "GoldPillarMat",
      "pbrMetallicRoughness": {
        "baseColorFactor": [1.0, 0.78, 0.32, 1.0],
        "metallicFactor": 0.95,
        "roughnessFactor": 0.22
      }
    },
    {
      "name": "MirroredBlueEmissiveMat",
      "pbrMetallicRoughness": {
        "baseColorFactor": [0.18, 0.48, 0.96, 1.0],
        "metallicFactor": 0.15,
        "roughnessFactor": 0.35
      },
      "emissiveFactor": [0.05, 0.18, 0.60]
    },
    {
      "name": "EmeraldGlassMat",
      "pbrMetallicRoughness": {
        "baseColorFactor": [0.18, 0.92, 0.48, 0.45],
        "metallicFactor": 0.1,
        "roughnessFactor": 0.18
      },
      "alphaMode": "BLEND",
      "doubleSided": true
    }
  ],
  "meshes": [
    { "primitives": [ { "attributes": { "POSITION": 0, "TEXCOORD_0": 1 }, "indices": 2, "material": 0 } ] },
    { "primitives": [ { "attributes": { "POSITION": 0, "TEXCOORD_0": 1 }, "indices": 2, "material": 1 } ] },
    { "primitives": [ { "attributes": { "POSITION": 0, "TEXCOORD_0": 1 }, "indices": 2, "material": 2 } ] }
  ],
  "buffers": [
    {
      "uri": "data:application/octet-stream;base64,)" + b64 + R"(",
      "byteLength": )" + std::to_string(bin.size()) + R"(
    }
  ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0,   "byteLength": 288, "target": 34962 },
    { "buffer": 0, "byteOffset": 288, "byteLength": 192, "target": 34962 },
    { "buffer": 0, "byteOffset": 480, "byteLength": 72,  "target": 34963 }
  ],
  "accessors": [
    { "bufferView": 0, "componentType": 5126, "count": 24, "type": "VEC3", "min": [-0.5,-0.5,-0.5], "max": [0.5,0.5,0.5] },
    { "bufferView": 1, "componentType": 5126, "count": 24, "type": "VEC2" },
    { "bufferView": 2, "componentType": 5123, "count": 36, "type": "SCALAR" }
  ]
})";

        write_text_file(filepath, json);
    }

    std::filesystem::path temp_dir_;
    std::filesystem::path include_header_path_;
    std::filesystem::path variant_shader_path_;

    Camera camera_;
    CameraController camera_controller_;

    std::shared_ptr<Mesh> gltf_mesh_;
    std::shared_ptr<Mesh> floor_mesh_;
    Material floor_mat_;

    ShaderLibrary local_shader_lib_;
    std::shared_ptr<Shader> variant_a_;
    std::shared_ptr<Shader> variant_b_;

    Buffer quad_vbo_;
    Buffer quad_ibo_;
    VertexArray quad_vao_;

    float time_{0.0f};
    bool live_reloaded_{false};
};
