//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "render/pass/RenderPass.hpp"

#include "render/Buffer.hpp"
#include "render/Material.hpp"
#include "render/Mesh.hpp"
#include "render/RenderContext.hpp"
#include "render/SceneRenderer.hpp"
#include "render/Shader.hpp"
#include "render/ShaderData.hpp"
#include "render/Texture.hpp"
#include "render/VertexArray.hpp"

namespace engine {
    void RenderFrameContext::reset_bind_cache() noexcept {
        last_bound_shader = nullptr;
        last_bound_material = nullptr;
        last_bound_mesh = nullptr;
    }

    void RenderFrameContext::draw_queue(const std::vector<DrawCommand>& queue) {
        reset_bind_cache();

        for (const DrawCommand& cmd : queue) {
            const Shader* shader = (cmd.shader && cmd.shader->valid()) ? cmd.shader : mesh_shader;
            if (!shader || !shader->valid()) {
                continue;
            }

            if (last_bound_shader != shader) {
                last_bound_shader = shader;
                last_bound_material = nullptr;
                shader->bind();
            }

            bind_mesh(*cmd.mesh);
            bind_material(*cmd.material, shader);

            rc.set_cull_mode(cmd.material->double_sided ? CullMode::None : CullMode::Back);
            shader->set_mat4("u_Model", transforms[cmd.transform_index]);

            const Submesh& submesh = cmd.mesh->submeshes()[cmd.submesh_index];
            rc.draw_indexed(submesh.index_count, submesh.first_index, submesh.vertex_offset);

            ++stats.draw_calls;
            stats.triangle_count += submesh.index_count / 3;
        }
    }

    void RenderFrameContext::bind_material(const Material& material, const Shader* active_shader) {
        if (last_bound_material == &material) {
            return;
        }
        last_bound_material = &material;
        ++stats.material_binds;

        const MaterialUniformData data = material.to_uniform_data();
        material_ubo.set_data(&data, sizeof(MaterialUniformData), 0);

        const Texture2D& albedo = material.albedo_map ? *material.albedo_map : white_texture;
        const Texture2D& normal = material.normal_map ? *material.normal_map : flat_normal_texture;
        const Texture2D& mr = material.metallic_roughness_map ? *material.metallic_roughness_map : white_texture;
        const Texture2D& ao = material.ao_map ? *material.ao_map : white_texture;
        const Texture2D& emiss = material.emissive_map ? *material.emissive_map : white_texture;

        albedo.bind(MATERIAL_SLOT_ALBEDO);
        normal.bind(MATERIAL_SLOT_NORMAL);
        mr.bind(MATERIAL_SLOT_METALLIC_ROUGHNESS);
        ao.bind(MATERIAL_SLOT_AO);
        emiss.bind(MATERIAL_SLOT_EMISSIVE);

        if (active_shader && material.on_bind) {
            material.on_bind(*active_shader);
        }
    }

    void RenderFrameContext::bind_mesh(const Mesh& mesh) {
        if (last_bound_mesh == &mesh) {
            return;
        }
        last_bound_mesh = &mesh;
        ++stats.mesh_binds;

        mesh_vao.bind_vertex_buffer(mesh.vertex_buffer());
        mesh_vao.bind_index_buffer(mesh.index_buffer());
    }
}
