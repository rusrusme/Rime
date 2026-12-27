//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include "MeshLoader.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <glm/gtc/type_ptr.hpp>
#include <stb_image.h>

#include "core/Log.hpp"
#include "render/Mesh.hpp"
#include "render/Texture.hpp"

namespace engine {
    namespace {
        void generate_normals(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
            for (auto& v : vertices) {
                v.normal = glm::vec3(0.0f);
            }

            for (size_t k = 0; k + 2 < indices.size(); k += 3) {
                Vertex& v0 = vertices[indices[k]];
                Vertex& v1 = vertices[indices[k + 1]];
                Vertex& v2 = vertices[indices[k + 2]];

                const glm::vec3 face_n = glm::cross(v1.position - v0.position, v2.position - v0.position);
                v0.normal              += face_n;
                v1.normal              += face_n;
                v2.normal              += face_n;
            }

            for (auto& v : vertices) {
                const float len = glm::length(v.normal);
                v.normal        = len > 1e-6f ? (v.normal / len) : glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }

        void generate_tangents(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
            std::vector tan1(vertices.size(), glm::vec3(0.0f));
            std::vector tan2(vertices.size(), glm::vec3(0.0f));

            for (size_t k = 0; k + 2 < indices.size(); k += 3) {
                const uint32_t i0 = indices[k];
                const uint32_t i1 = indices[k + 1];
                const uint32_t i2 = indices[k + 2];

                const Vertex& v0 = vertices[i0];
                const Vertex& v1 = vertices[i1];
                const Vertex& v2 = vertices[i2];

                const glm::vec3 e1   = v1.position - v0.position;
                const glm::vec3 e2   = v2.position - v0.position;
                const glm::vec2 duv1 = v1.uv - v0.uv;
                const glm::vec2 duv2 = v2.uv - v0.uv;

                const float denom = duv1.x * duv2.y - duv2.x * duv1.y;
                if (std::abs(denom) < 1e-8f) {
                    continue;
                }
                const float inv_denom = 1.0f / denom;

                const glm::vec3 sdir = (duv2.y * e1 - duv1.y * e2) * inv_denom;
                const glm::vec3 tdir = (duv1.x * e2 - duv2.x * e1) * inv_denom;

                tan1[i0] += sdir;
                tan1[i1] += sdir;
                tan1[i2] += sdir;

                tan2[i0] += tdir;
                tan2[i1] += tdir;
                tan2[i2] += tdir;
            }

            for (size_t i = 0; i < vertices.size(); ++i) {
                const glm::vec3 n = glm::length(vertices[i].normal) > 1e-6f
                                        ? glm::normalize(vertices[i].normal)
                                        : glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3& t1 = tan1[i];
                const glm::vec3& t2 = tan2[i];

                // Gram-Schmidt orthogonalize T against N
                const glm::vec3 ortho = t1 - n * glm::dot(n, t1);
                if (glm::dot(ortho, ortho) > 1e-8f) {
                    const glm::vec3 t   = glm::normalize(ortho);
                    const float w       = (glm::dot(glm::cross(n, t1), t2) < 0.0f) ? -1.0f : 1.0f;
                    vertices[i].tangent = glm::vec4(t, w);
                }
                else {
                    // Fallback orthogonal tangent when UVs are degenerate or missing
                    const glm::vec3 axis = std::abs(n.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
                    vertices[i].tangent  = glm::vec4(glm::normalize(glm::cross(axis, n)), 1.0f);
                }
            }
        }

        std::shared_ptr<Texture2D> load_gltf_image(
            const cgltf_image& img,
            const std::filesystem::path& gltf_filepath,
            const bool is_srgb) {
            int width       = 0;
            int height      = 0;
            int channels    = 0;
            stbi_uc* pixels = nullptr;

            // glTF UV origin is top-left; keeping flip=0 aligns row 0 with v=0 in OpenGL
            stbi_set_flip_vertically_on_load(0);

            if (img.buffer_view) {
                const auto* base_data    = static_cast<const uint8_t*>(img.buffer_view->buffer->data);
                const uint8_t* raw_bytes = base_data + img.buffer_view->offset;
                const auto raw_size      = static_cast<int>(img.buffer_view->size);
                pixels                   = stbi_load_from_memory(raw_bytes, raw_size, &width, &height, &channels, 4);
            }
            else if (img.uri) {
                const std::filesystem::path img_path = gltf_filepath.parent_path() / img.uri;
                pixels                               = stbi_load(img_path.string().c_str(), &width, &height, &channels, 4);
            }

            if (!pixels) {
                CORE_ERROR("[MeshLoader] Failed to decode image: '{}'", img.name ? img.name : "unnamed");
                return nullptr;
            }

            TextureSpec spec{};
            spec.width            = static_cast<uint32_t>(width);
            spec.height           = static_cast<uint32_t>(height);
            spec.format           = is_srgb ? TextureFormat::SRGBA8 : TextureFormat::RGBA8;
            spec.generate_mipmaps = true;

            const size_t byte_size = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
            auto texture           = std::make_shared<Texture2D>(spec, pixels, byte_size);
            stbi_image_free(pixels);

            return texture->valid() ? texture : nullptr;
        }

        AlphaMode to_alpha_mode(const cgltf_alpha_mode mode) {
            switch (mode) {
                case cgltf_alpha_mode_opaque: return AlphaMode::Opaque;
                case cgltf_alpha_mode_mask: return AlphaMode::Mask;
                case cgltf_alpha_mode_blend: return AlphaMode::Blend;
                default: return AlphaMode::Opaque;
            }
        }

        void append_gltf_mesh(
            const cgltf_data* data,
            const cgltf_mesh& mesh,
            const glm::mat4& world_transform,
            std::vector<Vertex>& all_vertices,
            std::vector<uint32_t>& all_indices,
            std::vector<Submesh>& submeshes) {
            const glm::mat3 linear_mat = glm::mat3(world_transform);
            const float det            = glm::determinant(linear_mat);
            const bool mirrored        = det < 0.0f;
            const glm::mat3 normal_mat = std::abs(det) > 1e-8f ? glm::transpose(glm::inverse(linear_mat)) : glm::mat3(1.0f);

            for (cgltf_size j = 0; j < mesh.primitives_count; ++j) {
                const cgltf_primitive& prim = mesh.primitives[j];
                if (prim.type != cgltf_primitive_type_triangles ||
                    prim.attributes_count == 0 ||
                    prim.attributes[0].data == nullptr) {
                    continue;
                }

                const cgltf_size vertex_count = prim.attributes[0].data->count;
                std::vector<Vertex> prim_vertices(vertex_count);
                bool has_normals  = false;
                bool has_tangents = false;

                for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                    const cgltf_attribute& attr = prim.attributes[a];
                    if (attr.type == cgltf_attribute_type_position) {
                        for (cgltf_size v = 0; v < vertex_count; ++v) {
                            cgltf_accessor_read_float(attr.data, v, &prim_vertices[v].position.x, 3);
                        }
                    }
                    else if (attr.type == cgltf_attribute_type_normal) {
                        has_normals = true;
                        for (cgltf_size v = 0; v < vertex_count; ++v) {
                            cgltf_accessor_read_float(attr.data, v, &prim_vertices[v].normal.x, 3);
                        }
                    }
                    else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) {
                        for (cgltf_size v = 0; v < vertex_count; ++v) {
                            cgltf_accessor_read_float(attr.data, v, &prim_vertices[v].uv.x, 2);
                        }
                    }
                    else if (attr.type == cgltf_attribute_type_tangent) {
                        has_tangents = true;
                        for (cgltf_size v = 0; v < vertex_count; ++v) {
                            cgltf_accessor_read_float(attr.data, v, &prim_vertices[v].tangent.x, 4);
                        }
                    }
                }

                std::vector<uint32_t> prim_indices;
                if (prim.indices) {
                    prim_indices.resize(prim.indices->count);
                    for (cgltf_size k = 0; k < prim.indices->count; ++k) {
                        prim_indices[k] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, k));
                    }
                }
                else {
                    prim_indices.resize(vertex_count);
                    for (uint32_t k = 0; k < vertex_count; ++k) {
                        prim_indices[k] = k;
                    }
                }

                // Bake node world transform into vertex data
                for (auto& v : prim_vertices) {
                    v.position = glm::vec3(world_transform * glm::vec4(v.position, 1.0f));
                    if (has_normals) {
                        const glm::vec3 n = normal_mat * v.normal;
                        v.normal          = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
                    }
                    if (has_tangents) {
                        const glm::vec3 t  = linear_mat * glm::vec3(v.tangent);
                        const glm::vec3 tn = glm::length(t) > 1e-6f ? glm::normalize(t) : glm::vec3(1.0f, 0.0f, 0.0f);
                        v.tangent          = glm::vec4(tn, mirrored ? -v.tangent.w : v.tangent.w);
                    }
                }

                // Preserve CCW front-face winding when a node has negative determinant (mirror scale)
                if (mirrored) {
                    for (size_t k = 0; k + 2 < prim_indices.size(); k += 3) {
                        std::swap(prim_indices[k + 1], prim_indices[k + 2]);
                    }
                }

                if (!has_normals && !prim_indices.empty()) {
                    generate_normals(prim_vertices, prim_indices);
                }
                if (!has_tangents && !prim_indices.empty()) {
                    generate_tangents(prim_vertices, prim_indices);
                }

                AABB submesh_bounds{};
                if (!prim_vertices.empty()) {
                    submesh_bounds.min = prim_vertices[0].position;
                    submesh_bounds.max = prim_vertices[0].position;
                    for (const auto& v : prim_vertices) {
                        submesh_bounds.min = glm::min(submesh_bounds.min, v.position);
                        submesh_bounds.max = glm::max(submesh_bounds.max, v.position);
                    }
                }

                uint32_t mat_index = 0;
                if (prim.material) {
                    mat_index = static_cast<uint32_t>(prim.material - data->materials);
                }

                submeshes.push_back(Submesh{
                                        .index_count    = static_cast<uint32_t>(prim_indices.size()),
                                        .first_index    = static_cast<uint32_t>(all_indices.size()),
                                        .vertex_offset  = static_cast<int32_t>(all_vertices.size()),
                                        .material_index = mat_index,
                                        .bounds         = submesh_bounds
                                    });

                all_vertices.insert(all_vertices.end(), prim_vertices.begin(), prim_vertices.end());
                all_indices.insert(all_indices.end(), prim_indices.begin(), prim_indices.end());
            }
        }

        void traverse_gltf_node(
            const cgltf_data* data,
            const cgltf_node* node,
            std::vector<Vertex>& all_vertices,
            std::vector<uint32_t>& all_indices,
            std::vector<Submesh>& submeshes) {
            if (!node) return;

            if (node->mesh) {
                cgltf_float world_raw[16];
                cgltf_node_transform_world(node, world_raw);
                const glm::mat4 world_transform = glm::make_mat4(world_raw);
                append_gltf_mesh(data, *node->mesh, world_transform, all_vertices, all_indices, submeshes);
            }

            for (cgltf_size i = 0; i < node->children_count; ++i) {
                traverse_gltf_node(data, node->children[i], all_vertices, all_indices, submeshes);
            }
        }
    }

    std::shared_ptr<Mesh> MeshLoader::load(const std::filesystem::path& filepath) {
        const std::string ext = filepath.extension().string();

        if (ext == ".glb" || ext == ".gltf") {
            return load_gltf(filepath);
        }

        CORE_ERROR("[MeshLoader] Unsupported format for file: '{}'", filepath.string());
        return nullptr;
    }

    std::shared_ptr<Mesh> MeshLoader::load_gltf(const std::filesystem::path& filepath) {
        cgltf_options options{};
        cgltf_data* data = nullptr;

        if (cgltf_parse_file(&options, filepath.string().c_str(), &data) != cgltf_result_success) {
            CORE_ERROR("[MeshLoader] Failed to parse glTF: '{}'", filepath.string());
            return nullptr;
        }

        if (cgltf_load_buffers(&options, data, filepath.string().c_str()) != cgltf_result_success) {
            CORE_ERROR("[MeshLoader] Failed to load glTF buffers: '{}'", filepath.string());
            cgltf_free(data);
            return nullptr;
        }

        // Mark base-color and emissive images as sRGB per glTF 2.0 spec; normal/MR/AO stay linear
        std::vector<bool> image_is_srgb(data->images_count, false);
        auto mark_srgb = [&](const cgltf_texture_view& view) {
            if (view.texture && view.texture->image) {
                const auto idx = static_cast<size_t>(view.texture->image - data->images);
                if (idx < image_is_srgb.size()) {
                    image_is_srgb[idx] = true;
                }
            }
        };
        for (cgltf_size i = 0; i < data->materials_count; ++i) {
            const auto& mat = data->materials[i];
            if (mat.has_pbr_metallic_roughness) {
                mark_srgb(mat.pbr_metallic_roughness.base_color_texture);
            }
            mark_srgb(mat.emissive_texture);
        }

        std::vector<std::shared_ptr<Texture2D> > loaded_images(data->images_count);
        for (cgltf_size i = 0; i < data->images_count; ++i) {
            loaded_images[i] = load_gltf_image(data->images[i], filepath, image_is_srgb[i]);
        }

        auto resolve_texture = [&](const cgltf_texture_view& view) -> std::shared_ptr<Texture2D> {
            if (view.texture && view.texture->image) {
                const auto img_idx = static_cast<size_t>(view.texture->image - data->images);
                if (img_idx < loaded_images.size()) {
                    return loaded_images[img_idx];
                }
            }
            return nullptr;
        };

        std::vector<Material> materials(data->materials_count);
        for (cgltf_size i = 0; i < data->materials_count; ++i) {
            const auto& gltf_mat = data->materials[i];
            Material& mat        = materials[i];

            mat.name         = gltf_mat.name ? gltf_mat.name : "Material_" + std::to_string(i);
            mat.double_sided = gltf_mat.double_sided;
            mat.alpha_mode   = to_alpha_mode(gltf_mat.alpha_mode);
            mat.alpha_cutoff = gltf_mat.alpha_cutoff;

            if (gltf_mat.has_pbr_metallic_roughness) {
                const auto& pbr            = gltf_mat.pbr_metallic_roughness;
                mat.albedo_map             = resolve_texture(pbr.base_color_texture);
                mat.metallic_roughness_map = resolve_texture(pbr.metallic_roughness_texture);
                mat.base_color_factor      = glm::vec4(
                                                  pbr.base_color_factor[0],
                                                  pbr.base_color_factor[1],
                                                  pbr.base_color_factor[2],
                                                  pbr.base_color_factor[3]
                                                 );
                mat.metallic_factor  = pbr.metallic_factor;
                mat.roughness_factor = pbr.roughness_factor;
            }

            if (gltf_mat.normal_texture.texture) {
                mat.normal_map   = resolve_texture(gltf_mat.normal_texture);
                mat.normal_scale = gltf_mat.normal_texture.scale;
            }

            if (gltf_mat.occlusion_texture.texture) {
                mat.ao_map      = resolve_texture(gltf_mat.occlusion_texture);
                mat.ao_strength = gltf_mat.occlusion_texture.scale;
            }

            mat.emissive_map    = resolve_texture(gltf_mat.emissive_texture);
            mat.emissive_factor = glm::vec3(
                                            gltf_mat.emissive_factor[0],
                                            gltf_mat.emissive_factor[1],
                                            gltf_mat.emissive_factor[2]
                                           );
        }

        std::vector<Vertex> all_vertices;
        std::vector<uint32_t> all_indices;
        std::vector<Submesh> submeshes;

        // Traverse scene node hierarchy to honor node transforms
        const cgltf_scene* scene = data->scene ? data->scene : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);
        if (scene && scene->nodes_count > 0) {
            for (cgltf_size i = 0; i < scene->nodes_count; ++i) {
                traverse_gltf_node(data, scene->nodes[i], all_vertices, all_indices, submeshes);
            }
        }
        else if (data->nodes_count > 0) {
            for (cgltf_size i = 0; i < data->nodes_count; ++i) {
                if (data->nodes[i].parent == nullptr) {
                    traverse_gltf_node(data, &data->nodes[i], all_vertices, all_indices, submeshes);
                }
            }
        }

        // Fallback for bare mesh-only glTFs with no scene/node graph
        if (all_vertices.empty()) {
            for (cgltf_size i = 0; i < data->meshes_count; ++i) {
                append_gltf_mesh(data, data->meshes[i], glm::mat4(1.0f), all_vertices, all_indices, submeshes);
            }
        }

        cgltf_free(data);

        if (all_vertices.empty() || all_indices.empty()) {
            CORE_ERROR("[MeshLoader] Loaded empty glTF mesh from: '{}'", filepath.string());
            return nullptr;
        }

        return std::make_shared<Mesh>(all_vertices, all_indices, std::move(submeshes), std::move(materials));
    }
}
