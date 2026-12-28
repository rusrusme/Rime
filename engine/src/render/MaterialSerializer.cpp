//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "../../include/render/MaterialSerializer.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

#include "asset/AssetManager.hpp"
#include "core/Log.hpp"

using json = nlohmann::json;

namespace engine {
    namespace {
        const char* alpha_mode_to_string(const AlphaMode mode) {
            switch (mode) {
                case AlphaMode::Mask: return "Mask";
                case AlphaMode::Blend: return "Blend";
                default: return "Opaque";
            }
        }

        AlphaMode alpha_mode_from_string(const std::string& s) {
            if (s == "Mask") return AlphaMode::Mask;
            if (s == "Blend") return AlphaMode::Blend;
            return AlphaMode::Opaque;
        }

        AssetHandle resolve_tex_handle(const json& textures, const char* key, const AssetManager& assets) {
            if (!textures.contains(key)) return {0};
            const auto& entry = textures[key];
            AssetHandle h{0};
            if (entry.contains("handle")) h = AssetHandle(entry["handle"].get<uint64_t>());
            if (!assets.metadata(h).valid() && entry.contains("path")) {
                h = assets.handle(entry["path"].get<std::string>());
            }
            return h;
        }
    }

    bool MaterialSerializer::save(const std::filesystem::path& filepath, const Material& mat, const AssetManager& assets) {
        std::filesystem::create_directories(filepath.parent_path());

        auto ser_tex = [&](const AssetHandle h) -> json {
            return {{"handle", static_cast<uint64_t>(h)}, {"path", assets.metadata(h).virtual_path}};
        };

        json root;
        root["name"]         = mat.name;
        root["base_color"]   = {mat.base_color_factor.r, mat.base_color_factor.g, mat.base_color_factor.b, mat.base_color_factor.a};
        root["emissive"]     = {mat.emissive_factor.r, mat.emissive_factor.g, mat.emissive_factor.b};
        root["metallic"]     = mat.metallic_factor;
        root["roughness"]    = mat.roughness_factor;
        root["normal_scale"] = mat.normal_scale;
        root["ao_strength"]  = mat.ao_strength;
        root["alpha_cutoff"] = mat.alpha_cutoff;
        root["alpha_mode"]   = alpha_mode_to_string(mat.alpha_mode);
        root["double_sided"] = mat.double_sided;

        json textures = json::object();
        if (mat.albedo_handle != 0) textures["albedo"] = ser_tex(mat.albedo_handle);
        if (mat.normal_handle != 0) textures["normal"] = ser_tex(mat.normal_handle);
        if (mat.metallic_roughness_handle != 0) textures["metallic_roughness"] = ser_tex(mat.metallic_roughness_handle);
        if (mat.ao_handle != 0) textures["ao"] = ser_tex(mat.ao_handle);
        if (mat.emissive_handle != 0) textures["emissive"] = ser_tex(mat.emissive_handle);
        root["textures"] = std::move(textures);

        std::ofstream out(filepath);
        if (!out.is_open()) {
            CORE_ERROR("[MaterialSerializer] Failed to write '{}'", filepath.string());
            return false;
        }
        out << root.dump(4);
        CORE_INFO("[MaterialSerializer] Saved material '{}' to '{}'", mat.name, std::filesystem::absolute(filepath).string());
        return true;
    }

    std::shared_ptr<Material> MaterialSerializer::load(const std::filesystem::path& filepath, AssetManager& assets) {
        std::ifstream in(filepath);
        if (!in.is_open()) {
            CORE_ERROR("[MaterialSerializer] Failed to open '{}'", filepath.string());
            return nullptr;
        }

        json root;
        try {
            in >> root;
        }
        catch (const json::parse_error& e) {
            CORE_ERROR("[MaterialSerializer] Parse error in '{}': {}", filepath.string(), e.what());
            return nullptr;
        }

        auto mat  = std::make_shared<Material>();
        mat->name = root.value("name", filepath.stem().string());

        if (root.contains("base_color") && root["base_color"].size() == 4) {
            const auto& c          = root["base_color"];
            mat->base_color_factor = {c[0], c[1], c[2], c[3]};
        }
        if (root.contains("emissive") && root["emissive"].size() == 3) {
            const auto& e        = root["emissive"];
            mat->emissive_factor = {e[0], e[1], e[2]};
        }

        mat->metallic_factor  = root.value("metallic", 1.0f);
        mat->roughness_factor = root.value("roughness", 1.0f);
        mat->normal_scale     = root.value("normal_scale", 1.0f);
        mat->ao_strength      = root.value("ao_strength", 1.0f);
        mat->alpha_cutoff     = root.value("alpha_cutoff", 0.5f);
        mat->alpha_mode       = alpha_mode_from_string(root.value("alpha_mode", std::string("Opaque")));
        mat->double_sided     = root.value("double_sided", false);

        if (root.contains("textures") && root["textures"].is_object()) {
            const auto& t                  = root["textures"];
            mat->albedo_handle             = resolve_tex_handle(t, "albedo", assets);
            mat->normal_handle             = resolve_tex_handle(t, "normal", assets);
            mat->metallic_roughness_handle = resolve_tex_handle(t, "metallic_roughness", assets);
            mat->ao_handle                 = resolve_tex_handle(t, "ao", assets);
            mat->emissive_handle           = resolve_tex_handle(t, "emissive", assets);

            mat->albedo_map             = assets.get<Texture2D>(mat->albedo_handle);
            mat->normal_map             = assets.get<Texture2D>(mat->normal_handle);
            mat->metallic_roughness_map = assets.get<Texture2D>(mat->metallic_roughness_handle);
            mat->ao_map                 = assets.get<Texture2D>(mat->ao_handle);
            mat->emissive_map           = assets.get<Texture2D>(mat->emissive_handle);
        }

        return mat;
    }
}
