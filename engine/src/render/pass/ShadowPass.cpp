//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/ShadowPass.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "render/Frustum.hpp"
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/Texture.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void ShadowPass::init(RenderContext& /*context*/, ShaderLibrary& shaders) {
        shadow_ubo_ = std::make_unique<Buffer>(sizeof(ShadowUniformData), nullptr, BufferUsage::Dynamic);
        shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);

        shadow_fbo_ = std::make_unique<Framebuffer>(FramebufferSpec{
            .width         = 2048,
            .height        = 2048,
            .layers        = SHADOW_CASCADE_COUNT,
            .samples       = 1,
            .depth_compare = true,
            .attachments   = {TextureFormat::Depth32F}
        });

        shadow_opaque_shader_ = shaders.load("shadow_opaque", "engine://shaders/shadow.shader");
        shadow_masked_shader_ = shaders.load("shadow_masked", "engine://shaders/shadow.shader", {
                                                 {.name = "ALPHA_TEST", .value = ""}
                                             });
    }

    void ShadowPass::shutdown() {
        shadow_masked_shader_.reset();
        shadow_opaque_shader_.reset();
        shadow_fbo_.reset();
        shadow_ubo_.reset();
    }

    void ShadowPass::on_settings_changed(const SceneRenderSettings& settings) {
        const uint32_t res = std::max(settings.shadows.resolution, 256u);
        if (shadow_fbo_ && shadow_fbo_->width() != res) {
            shadow_fbo_->resize(res, res);
        }
    }

    void ShadowPass::execute(RenderFrameContext& frame) {
        const bool active = frame.settings.shadows.enabled &&
                frame.directional_cast_shadows &&
                frame.light_data.directional.direction_intensity.w > 0.0f &&
                shadow_fbo_ && shadow_fbo_->valid() &&
                shadow_opaque_shader_ && shadow_opaque_shader_->valid() &&
                !frame.shadow_queue.empty();

        if (!active) {
            shadow_data_.shadow_params = glm::vec4(0.0f);
            shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);
            shadow_ubo_->set_data(&shadow_data_, sizeof(ShadowUniformData), 0);
            if (shadow_fbo_ && shadow_fbo_->has_depth_attachment()) {
                shadow_fbo_->depth_attachment().bind(SHADOW_MAP_SLOT);
            }
            return;
        }

        ScopedDebugGroup debug_group(frame.rc, "CSM Shadow Pass");

        compute_cascades(frame);
        shadow_ubo_->bind_uniform(SHADOW_UBO_BINDING);
        shadow_ubo_->set_data(&shadow_data_, sizeof(ShadowUniformData), 0);

        frame.rc.apply_state(RenderState{
            .depth_test     = true,
            .depth_write    = true,
            .depth_func     = DepthFunc::Less,
            .blend_mode     = BlendMode::None,
            .cull_mode      = CullMode::Back,
            .color_write    = false,
            .polygon_offset = true,
            .poly_factor    = 1.5f,
            .poly_units     = 2.0f
        });

        frame.mesh_vao.bind();

        for (uint32_t c = 0; c < SHADOW_CASCADE_COUNT; ++c) {
            shadow_fbo_->bind_layer(c);
            shadow_fbo_->clear_depth(1.0f);

            const glm::mat4& light_vp = shadow_data_.light_space_matrices[c];
            const Frustum cascade_frustum = Frustum::from_view_projection(light_vp);

            frame.reset_bind_cache();
            const Shader* active_shader = nullptr;

            for (const ShadowDrawCommand& cmd : frame.shadow_queue) {
                if (!cascade_frustum.intersects_aabb(cmd.world_bounds)) {
                    continue;
                }

                const Shader* target_shader = cmd.alpha_masked ? shadow_masked_shader_.get() : shadow_opaque_shader_.get();
                if (!target_shader || !target_shader->valid()) {
                    continue;
                }

                if (active_shader != target_shader) {
                    active_shader = target_shader;
                    active_shader->bind();
                    active_shader->set_mat4("u_LightSpaceMatrix", light_vp);
                }

                frame.bind_mesh(*cmd.mesh);
                if (cmd.alpha_masked) {
                    frame.bind_material(*cmd.material);
                }

                frame.rc.set_cull_mode(cmd.material->double_sided ? CullMode::None : CullMode::Back);
                active_shader->set_mat4("u_Model", frame.transforms[cmd.transform_index]);

                const Submesh& submesh = cmd.mesh->submeshes()[cmd.submesh_index];
                frame.rc.draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);

                ++frame.stats.shadow_draws;
                ++frame.stats.draw_calls;
                frame.stats.triangle_count += submesh.index_count / 3;
            }
        }

        Shader::unbind();
        Framebuffer::unbind();
        frame.rc.set_color_write(true);
        frame.rc.set_polygon_offset(false);

        shadow_fbo_->depth_attachment().bind(SHADOW_MAP_SLOT);
    }

    void ShadowPass::compute_cascades(const RenderFrameContext& frame) {
        const float p22 = frame.camera_projection[2][2];
        const float p32 = frame.camera_projection[3][2];
        float cam_near = 0.1f;
        float cam_far = 1000.0f;

        if (std::abs(p22 - 1.0f) > 1e-5f && std::abs(p22 + 1.0f) > 1e-5f) {
            const float n = p32 / (p22 - 1.0f);
            const float f = p32 / (p22 + 1.0f);
            if (n > 0.0f && f > n) {
                cam_near = n;
                cam_far = f;
            }
        }

        const auto& shadow_settings = frame.settings.shadows;
        const float shadow_far = std::max(std::min(cam_far, shadow_settings.max_distance), cam_near + 1.0f);
        const float lambda = std::clamp(shadow_settings.split_lambda, 0.0f, 1.0f);

        std::array<float, SHADOW_CASCADE_COUNT> splits{};
        for (uint32_t i = 0; i < SHADOW_CASCADE_COUNT; ++i) {
            const float p = static_cast<float>(i + 1) / static_cast<float>(SHADOW_CASCADE_COUNT);
            const float log_s = cam_near * std::pow(shadow_far / cam_near, p);
            const float uni_s = cam_near + (shadow_far - cam_near) * p;
            splits[i] = uni_s + (log_s - uni_s) * lambda;
            shadow_data_.cascade_splits[static_cast<int>(i)] = splits[i];
        }

        const glm::mat4 inv_vp = glm::inverse(frame.camera_view_projection);
        std::array<glm::vec3, 4> near_corners{};
        std::array<glm::vec3, 4> far_corners{};

        constexpr std::array<glm::vec2, 4> ndc_xy = {
            {
                {-1.0f, -1.0f},
                {1.0f, -1.0f},
                {1.0f, 1.0f},
                {-1.0f, 1.0f},
            }
        };

        for (size_t i = 0; i < 4; ++i) {
            const glm::vec4 n_pt = inv_vp * glm::vec4(ndc_xy[i], -1.0f, 1.0f);
            const glm::vec4 f_pt = inv_vp * glm::vec4(ndc_xy[i], 1.0f, 1.0f);
            near_corners[i] = glm::vec3(n_pt) / n_pt.w;
            far_corners[i] = glm::vec3(f_pt) / f_pt.w;
        }

        const glm::vec3 light_dir = glm::normalize(glm::vec3(frame.light_data.directional.direction_intensity));
        const glm::vec3 up = (std::abs(light_dir.y) > 0.99f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::mat4 light_view = glm::lookAt(glm::vec3(0.0f), -light_dir, up);

        const float inv_cam_range = 1.0f / std::max(cam_far - cam_near, 1e-4f);
        const auto resolution = static_cast<float>(shadow_fbo_->width());

        float prev_split = cam_near;
        for (uint32_t c = 0; c < SHADOW_CASCADE_COUNT; ++c) {
            const float t0 = (prev_split - cam_near) * inv_cam_range;
            const float t1 = (splits[c] - cam_near) * inv_cam_range;

            std::array<glm::vec3, 8> slice_corners{};
            glm::vec3 center{0.0f};
            for (size_t i = 0; i < 4; ++i) {
                slice_corners[i] = glm::mix(near_corners[i], far_corners[i], t0);
                slice_corners[i + 4] = glm::mix(near_corners[i], far_corners[i], t1);
                center += slice_corners[i] + slice_corners[i + 4];
            }
            center *= 0.125f;

            float radius = 0.0f;
            for (const glm::vec3& corner : slice_corners) {
                radius = std::max(radius, glm::length(corner - center));
            }
            radius = std::ceil(radius * 16.0f) / 16.0f;

            const float texel_size = (2.0f * radius) / resolution;
            shadow_data_.cascade_texel_sizes[static_cast<int>(c)] = texel_size;

            glm::vec3 ls_center = glm::vec3(light_view * glm::vec4(center, 1.0f));
            ls_center.x = std::floor(ls_center.x / texel_size) * texel_size;
            ls_center.y = std::floor(ls_center.y / texel_size) * texel_size;

            const float z_pad = std::max(radius * 2.0f, shadow_settings.caster_padding);
            const float max_ls_z = ls_center.z + radius + z_pad;
            const float min_ls_z = ls_center.z - radius;

            const glm::mat4 light_proj = glm::ortho(
                ls_center.x - radius, ls_center.x + radius,
                ls_center.y - radius, ls_center.y + radius,
                -max_ls_z, -min_ls_z
            );

            shadow_data_.light_space_matrices[c] = light_proj * light_view;
            prev_split = splits[c];
        }

        shadow_data_.shadow_params = glm::vec4(
            shadow_settings.depth_bias,
            shadow_settings.normal_bias,
            1.0f,
            shadow_settings.debug_cascades ? 1.0f : 0.0f
        );
    }
}