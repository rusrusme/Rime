//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/PointShadowPass.hpp"

#include <algorithm>
#include <array>
#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>

#include "core/Log.hpp"
#include "render/Frustum.hpp"
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderLibrary.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    namespace {
        struct CubeFaceDir {
            glm::vec3 target;
            glm::vec3 up;
        };

        // OpenGL cubemap face order: +X, -X, +Y, -Y, +Z, -Z
        constexpr std::array<CubeFaceDir, 6> kCubeFaces = {
            {
                {{ 1.0f,  0.0f,  0.0f}, {0.0f, -1.0f,  0.0f}},
                {{-1.0f,  0.0f,  0.0f}, {0.0f, -1.0f,  0.0f}},
                {{ 0.0f,  1.0f,  0.0f}, {0.0f,  0.0f,  1.0f}},
                {{ 0.0f, -1.0f,  0.0f}, {0.0f,  0.0f, -1.0f}},
                {{ 0.0f,  0.0f,  1.0f}, {0.0f, -1.0f,  0.0f}},
                {{ 0.0f,  0.0f, -1.0f}, {0.0f, -1.0f,  0.0f}},
            }
        };

        bool sphere_intersects_aabb(const glm::vec3& center, const float radius_sq, const AABB& box) {
            const glm::vec3 closest = glm::clamp(center, box.min, box.max);
            const glm::vec3 delta = closest - center;
            return glm::dot(delta, delta) <= radius_sq;
        }
    }

    void PointShadowPass::init(RenderContext& /*context*/, ShaderLibrary& shaders) {
        point_shadow_ubo_ = std::make_unique<Buffer>(sizeof(PointShadowUniformData), nullptr, BufferUsage::Dynamic);
        point_shadow_ubo_->bind_uniform(POINT_SHADOW_UBO_BINDING);

        shadow_opaque_shader_ = shaders.load("point_shadow_opaque", "engine://shaders/shadow.shader");
        shadow_masked_shader_ = shaders.load("point_shadow_masked", "engine://shaders/shadow.shader", {
                                                 {.name = "ALPHA_TEST", .value = ""}
                                             });

        light_casters_.reserve(256);
        rebuild_targets(resolution_);
    }

    void PointShadowPass::shutdown() {
        light_casters_.clear();
        shadow_masked_shader_.reset();
        shadow_opaque_shader_.reset();
        release_targets();
        point_shadow_ubo_.reset();
    }

    void PointShadowPass::on_settings_changed(const SceneRenderSettings& settings) {
        const uint32_t target_res = std::max(settings.point_shadows.resolution, 128u);
        if (target_res != resolution_ || fbo_ == 0) {
            rebuild_targets(target_res);
        }
    }

    void PointShadowPass::rebuild_targets(const uint32_t resolution) {
        release_targets();
        resolution_ = std::max(resolution, 128u);

        constexpr GLsizei total_layers = static_cast<GLsizei>(MAX_SHADOW_POINT_LIGHTS * 6u);

        glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &depth_tex_);
        glTextureStorage3D(
            depth_tex_, 1, GL_DEPTH_COMPONENT32F,
            static_cast<GLsizei>(resolution_),
            static_cast<GLsizei>(resolution_),
            total_layers
        );

        glTextureParameteri(depth_tex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(depth_tex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(depth_tex_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(depth_tex_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(depth_tex_, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTextureParameteri(depth_tex_, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTextureParameteri(depth_tex_, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

        glCreateFramebuffers(1, &fbo_);
        glNamedFramebufferDrawBuffer(fbo_, GL_NONE);
        glNamedFramebufferReadBuffer(fbo_, GL_NONE);
        glNamedFramebufferTextureLayer(fbo_, GL_DEPTH_ATTACHMENT, depth_tex_, 0, 0);

        const GLenum status = glCheckNamedFramebufferStatus(fbo_, GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            CORE_ERROR("[PointShadowPass] Incomplete cubemap-array framebuffer (status: 0x{:X})", status);
            release_targets();
            return;
        }

        // Clear all layer-faces once on creation so unused slices hold clean far depth
        constexpr float clear_depth = 1.0f;
        for (GLsizei layer = 0; layer < total_layers; ++layer) {
            glNamedFramebufferTextureLayer(fbo_, GL_DEPTH_ATTACHMENT, depth_tex_, 0, layer);
            glClearNamedFramebufferfv(fbo_, GL_DEPTH, 0, &clear_depth);
        }
    }

    void PointShadowPass::release_targets() {
        if (fbo_ != 0) {
            glDeleteFramebuffers(1, &fbo_);
            fbo_ = 0;
        }
        if (depth_tex_ != 0) {
            glDeleteTextures(1, &depth_tex_);
            depth_tex_ = 0;
        }
    }

    void PointShadowPass::execute(RenderFrameContext& frame) {
        // Default every point light to unshadowed (-1.0)
        for (auto& info : shadow_data_.light_shadow_info) {
            info = glm::vec4(-1.0f, 0.1f, 1.0f, 0.0f);
        }

        const auto& ps = frame.settings.point_shadows;
        const uint32_t light_count = std::min(frame.light_data.point_light_count, MAX_POINT_LIGHTS);

        const bool pass_ready = ps.enabled &&
                fbo_ != 0 && depth_tex_ != 0 &&
                shadow_opaque_shader_ && shadow_opaque_shader_->valid() &&
                light_count > 0 &&
                !frame.shadow_queue.empty();

        if (!pass_ready) {
            shadow_data_.params = glm::vec4(0.0f);
            point_shadow_ubo_->bind_uniform(POINT_SHADOW_UBO_BINDING);
            point_shadow_ubo_->set_data(&shadow_data_, sizeof(PointShadowUniformData), 0);
            if (depth_tex_ != 0) {
                glBindTextureUnit(POINT_SHADOW_MAP_SLOT, depth_tex_);
            }
            return;
        }

        // Collect visible shadow-casting point lights, prioritized by distance to camera
        struct ShadowLightCandidate {
            uint32_t light_index;
            float dist_sq;
        };
        std::array<ShadowLightCandidate, MAX_POINT_LIGHTS> candidates{};
        uint32_t candidate_count = 0;

        const Frustum cam_frustum = Frustum::from_view_projection(frame.camera_view_projection);

        for (uint32_t i = 0; i < light_count; ++i) {
            if (!frame.point_light_cast_shadows[i]) {
                continue;
            }
            const PointLightGPU& light = frame.light_data.point_lights[i];
            const float radius = light.position_radius.w;
            const float intensity = light.color_intensity.w;
            if (radius <= 0.05f || intensity <= 0.0f) {
                continue;
            }

            const glm::vec3 pos(light.position_radius);
            const AABB light_bounds{pos - glm::vec3(radius), pos + glm::vec3(radius)};
            if (frame.settings.frustum_culling && !cam_frustum.intersects_aabb(light_bounds)) {
                continue;
            }

            const glm::vec3 to_cam = pos - frame.camera_position;
            candidates[candidate_count++] = ShadowLightCandidate{
                .light_index = i,
                .dist_sq     = glm::dot(to_cam, to_cam)
            };
        }

        if (candidate_count == 0) {
            shadow_data_.params = glm::vec4(0.0f);
            point_shadow_ubo_->bind_uniform(POINT_SHADOW_UBO_BINDING);
            point_shadow_ubo_->set_data(&shadow_data_, sizeof(PointShadowUniformData), 0);
            glBindTextureUnit(POINT_SHADOW_MAP_SLOT, depth_tex_);
            return;
        }

        if (candidate_count > MAX_SHADOW_POINT_LIGHTS) {
            std::sort(candidates.begin(), candidates.begin() + candidate_count,
                      [](const ShadowLightCandidate& a, const ShadowLightCandidate& b) {
                          return a.dist_sq < b.dist_sq;
                      });
        }

        ScopedDebugGroup debug_group(frame.rc, "Point Light Shadow Pass");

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

        uint32_t allocated_slots = 0;

        for (uint32_t c = 0; c < candidate_count && allocated_slots < MAX_SHADOW_POINT_LIGHTS; ++c) {
            const uint32_t light_idx = candidates[c].light_index;
            const PointLightGPU& light = frame.light_data.point_lights[light_idx];
            const glm::vec3 light_pos(light.position_radius);
            const float far_plane = light.position_radius.w;
            const float radius_sq = far_plane * far_plane;

            // Pre-filter casters against this light's bounding sphere
            light_casters_.clear();
            for (const ShadowDrawCommand& cmd : frame.shadow_queue) {
                if (sphere_intersects_aabb(light_pos, radius_sq, cmd.world_bounds)) {
                    light_casters_.push_back(&cmd);
                }
            }
            if (light_casters_.empty()) {
                continue;
            }

            const uint32_t slot = allocated_slots++;
            const float near_plane = std::min(std::max(ps.near_plane, 0.01f), far_plane * 0.25f);
            const glm::mat4 light_proj = glm::perspective(glm::half_pi<float>(), 1.0f, near_plane, far_plane);

            shadow_data_.light_shadow_info[light_idx] = glm::vec4(
                static_cast<float>(slot),
                near_plane,
                far_plane,
                0.0f
            );

            for (uint32_t face = 0; face < 6; ++face) {
                const GLint layer = static_cast<GLint>(slot * 6u + face);
                glNamedFramebufferTextureLayer(fbo_, GL_DEPTH_ATTACHMENT, depth_tex_, 0, layer);
                glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
                glViewport(0, 0, static_cast<GLsizei>(resolution_), static_cast<GLsizei>(resolution_));

                constexpr float clear_depth = 1.0f;
                glClearNamedFramebufferfv(fbo_, GL_DEPTH, 0, &clear_depth);

                const glm::mat4 light_view = glm::lookAt(
                    light_pos,
                    light_pos + kCubeFaces[face].target,
                    kCubeFaces[face].up
                );
                const glm::mat4 light_vp = light_proj * light_view;
                const Frustum face_frustum = Frustum::from_view_projection(light_vp);

                frame.reset_bind_cache();
                const Shader* active_shader = nullptr;

                for (const ShadowDrawCommand* cmd : light_casters_) {
                    if (!face_frustum.intersects_aabb(cmd->world_bounds)) {
                        continue;
                    }

                    const Shader* target_shader = cmd->alpha_masked
                                                  ? shadow_masked_shader_.get()
                                                  : shadow_opaque_shader_.get();
                    if (!target_shader || !target_shader->valid()) {
                        continue;
                    }

                    if (active_shader != target_shader) {
                        active_shader = target_shader;
                        active_shader->bind();
                        active_shader->set_mat4("u_LightSpaceMatrix", light_vp);
                    }

                    frame.bind_mesh(*cmd->mesh);
                    if (cmd->alpha_masked) {
                        frame.bind_material(*cmd->material);
                    }

                    frame.rc.set_cull_mode(cmd->material->double_sided ? CullMode::None : CullMode::Back);
                    active_shader->set_mat4("u_Model", frame.transforms[cmd->transform_index]);

                    const Submesh& submesh = cmd->mesh->submeshes()[cmd->submesh_index];
                    frame.rc.draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);

                    ++frame.stats.point_shadow_draws;
                    ++frame.stats.shadow_draws;
                    ++frame.stats.draw_calls;
                    frame.stats.triangle_count += submesh.index_count / 3;
                }
            }
        }

        Shader::unbind();
        Framebuffer::unbind();
        frame.rc.set_color_write(true);
        frame.rc.set_polygon_offset(false);

        shadow_data_.params = glm::vec4(
            std::max(ps.depth_bias, 0.0f),
            std::max(ps.normal_bias, 0.0f),
            allocated_slots > 0 ? 1.0f : 0.0f,
            std::max(ps.pcf_radius, 0.0f)
        );
        point_shadow_ubo_->bind_uniform(POINT_SHADOW_UBO_BINDING);
        point_shadow_ubo_->set_data(&shadow_data_, sizeof(PointShadowUniformData), 0);
        glBindTextureUnit(POINT_SHADOW_MAP_SLOT, depth_tex_);
    }
}