//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#include "Inspector.hpp"

#include <algorithm>

#include "Config.hpp"
#include "asset/AssetManager.hpp"
#include "audio/AudioSystem.hpp"
#include "command/CommandHistory.hpp"
#include "command/EditorCommands.hpp"
#include "command/Transaction.hpp"
#include "core/SystemContext.hpp"
#include "glm/gtc/type_ptr.hpp"
#include "render/MaterialSerializer.hpp"
#include "render/Mesh.hpp"
#include "ui/panel/Hierarchy.hpp"

namespace {
    void begin_property_grid(const char* table_id = "PropertyGrid") {
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(4.0f, 3.0f));
        ImGui::BeginTable(table_id, 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX);
        ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 90.0f);
        ImGui::TableSetupColumn("Widget", ImGuiTableColumnFlags_WidthStretch);
    }

    void end_property_grid() {
        ImGui::EndTable();
        ImGui::PopStyleVar();
    }

    void draw_property_label(const char* label) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-1.0f);
    }

    void begin_card_panel(const char* id, float rounding = 5.0f) {
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.13f, 0.13f, 0.15f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.24f, 0.28f, 1.0f));

        ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY, 0);
    }

    void end_card_panel() {
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }

    struct Vec3ControlState {
        bool activated = false;
        bool deactivated = false;
    };

    Vec3ControlState draw_vec3_control(const std::string& label, glm::vec3& values, float reset_value = 0.0f, float speed = 0.1f) {
        Vec3ControlState state{};
        ImGui::PushID(label.c_str());

        draw_property_label(label.c_str());

        const float avail_width = ImGui::GetContentRegionAvail().x;
        const float item_width = (avail_width - 8.0f) / 3.0f;

        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

        const ImGuiIO& io = ImGui::GetIO();

        auto draw_axis = [&](const char* id, float& val, const char* format, const ImVec4& border_color) {
            ImGui::PushStyleColor(ImGuiCol_Border, border_color);
            ImGui::SetNextItemWidth(item_width);
            ImGui::DragFloat(id, &val, speed, 0.0f, 0.0f, format, ImGuiSliderFlags_NoInput);

            if (ImGui::IsItemActivated()) {
                state.activated = true;
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                state.deactivated = true;
            }

            if (ImGui::IsItemHovered() && io.KeyCtrl && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                val = reset_value;
                state.activated = true;
                state.deactivated = true;
            }
            ImGui::PopStyleColor();
        };

        // --- X AXIS (RED BORDER) ---
        draw_axis("##X", values.x, "X: %.2f", ImVec4(0.85f, 0.25f, 0.25f, 0.85f));
        ImGui::SameLine();

        // --- Y AXIS (GREEN BORDER) ---
        draw_axis("##Y", values.y, "Y: %.2f", ImVec4(0.25f, 0.75f, 0.35f, 0.85f));
        ImGui::SameLine();

        // --- Z AXIS (BLUE BORDER) ---
        draw_axis("##Z", values.z, "Z: %.2f", ImVec4(0.30f, 0.50f, 0.90f, 0.85f));

        ImGui::PopStyleVar(2);
        ImGui::PopID();

        return state;
    }

    // Unified Component Header
    template<typename T, typename UIFunction>
    void draw_component_header(const std::string& title, engine::Entity entity, UIFunction ui_function, bool allow_removal = true) {
        if (!entity.has_component<T>()) return;

        constexpr ImGuiTreeNodeFlags tree_flags = ImGuiTreeNodeFlags_DefaultOpen
                | ImGuiTreeNodeFlags_Framed
                | ImGuiTreeNodeFlags_SpanAvailWidth
                | ImGuiTreeNodeFlags_AllowOverlap
                | ImGuiTreeNodeFlags_FramePadding;

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 4.0f));
        ImGui::Spacing();

        std::string popup_id = title + "_HeaderContextMenu";
        const bool open = ImGui::TreeNodeEx(reinterpret_cast<void*>(typeid(T).hash_code()), tree_flags, "%s", title.c_str());
        ImGui::PopStyleVar();

        bool remove_component = false;
        if (ImGui::BeginPopupContextItem(popup_id.c_str())) {
            if constexpr (std::is_same_v<T, engine::TransformComponent>) {
                if (ImGui::MenuItem("Reset Transform")) {
                    auto& transform = entity.get_component<engine::TransformComponent>();
                    transform.position = glm::vec3(0.0f);
                    transform.rotation = glm::vec3(0.0f);
                    transform.scale = glm::vec3(1.0f);
                }
            }
            else if (allow_removal) {
                if (ImGui::MenuItem("Remove Component")) {
                    remove_component = true;
                }
            }
            ImGui::EndPopup();
        }

        if (open) {
            ImGui::Unindent();

            begin_property_grid((title + "_Grid").c_str());
            ui_function(entity.get_component<T>());
            end_property_grid();

            ImGui::Indent();
            ImGui::TreePop();
        }

        if (remove_component) {
            entity.remove_component<T>();
        }
    }

    void push_asset_id(const engine::AssetHandle handle) {
        ImGui::PushID(reinterpret_cast<const void*>(static_cast<uint64_t>(handle)));
    }

    std::string asset_display_name(const engine::AssetMetadata& meta) {
        if (!meta.filepath.empty()) {
            return meta.filepath.stem().string();
        }
        constexpr std::string_view kPrimitivePrefix = "primitive://";
        if (meta.virtual_path.starts_with(kPrimitivePrefix)) {
            std::string name = meta.virtual_path.substr(kPrimitivePrefix.size());
            if (!name.empty()) {
                if (name[0] >= 'a' && name[0] <= 'z') {
                    name[0] = static_cast<char>(name[0] - ('a' - 'A'));
                }
                return name;
            }
        }
        if (!meta.virtual_path.empty()) {
            return meta.virtual_path;
        }
        return "Unnamed Asset";
    }
}

namespace editor {
    void Inspector::on_init(SystemContext& context) {
        UIComponent::on_init(context);
    }

    void Inspector::on_render_ui(SystemContext& context) {
        if (!visible_) return;

        ImGui::Begin("Inspector");

        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
            Shortcuts::set_active_context(shortcut_context());
        }

        auto& selected_entity = context.get<SelectionContext>().selected_entity;
        if (selected_entity) {
            draw_component(selected_entity, context);
        }

        ImGui::End();
    }

    void Inspector::load_config() {
        visible_ = config::get_value("InspectorPanel_visible", visible_);
    }

    void Inspector::save_config() {
        config::set_value("InspectorPanel_visible", visible_);
    }

    void Inspector::draw_component(Entity entity, SystemContext& context) const {
        draw_header_section(entity);
        draw_transform_component(entity, context);
        draw_mesh_component(entity, context);
        draw_material_component(entity, context);
        // draw_lod_component(entity, context);
        draw_lighting_components(entity);
        // draw_box_collider_component(entity, context);
        draw_audio_source_component(entity, context);
        draw_rigid_body_component(entity, context);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        draw_add_component_button(entity, context);
    }

    void Inspector::draw_header_section(Entity entity) const {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 6));

        bool is_active = entity.is_active();
        if (ImGui::Checkbox("##Active", &is_active)) {
            entity.set_active(is_active);
        }
        ImGui::SameLine();

        if (entity.has_component<LabelComponent>()) {
            auto& label = entity.get_component<LabelComponent>();

            char buffer[256]{};
            std::strncpy(buffer, label.tag.c_str(), sizeof(buffer) - 1);

            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (ImGui::InputText("##Tag", buffer, sizeof(buffer))) {
                label.tag = std::string(buffer);
            }
        }
        ImGui::PopStyleVar();
        ImGui::Spacing();
    }

    void Inspector::draw_transform_component(Entity entity, SystemContext& context) const {
        static UUID s_editing_uuid = 0;
        static TransformComponent s_initial_transform{};
        static bool s_is_editing = false;

        draw_component_header<TransformComponent>("Transform", entity, [&](auto& transform) {
            Vec3ControlState pos_state = draw_vec3_control("Position", transform.position, 0.0f, 0.1f);

            auto wrap_angle_360 = [](float angle) {
                angle = std::fmod(angle, 360.0f);
                return angle < 0.0f ? angle + 360.0f : angle;
            };

            glm::vec3 prev_rotation = transform.rotation;
            Vec3ControlState rot_state = draw_vec3_control("Rotation", transform.rotation, 0.0f, 1.0f);
            if (prev_rotation != transform.rotation) {
                transform.rotation.x = wrap_angle_360(transform.rotation.x);
                transform.rotation.y = wrap_angle_360(transform.rotation.y);
                transform.rotation.z = wrap_angle_360(transform.rotation.z);
            }

            Vec3ControlState scale_state = draw_vec3_control("Scale", transform.scale, 1.0f, 0.05f);

            bool any_activated = pos_state.activated || rot_state.activated || scale_state.activated;
            bool any_deactivated = pos_state.deactivated || rot_state.deactivated || scale_state.deactivated;

            if (any_activated && !s_is_editing) {
                s_is_editing = true;
                s_editing_uuid = entity.uuid();
                s_initial_transform = transform;
            }

            if (any_deactivated && s_is_editing && s_editing_uuid == entity.uuid()) {
                if (s_initial_transform.position != transform.position ||
                    s_initial_transform.rotation != transform.rotation ||
                    s_initial_transform.scale != transform.scale) {
                    auto& history = context.get<CommandHistory>();
                    Transaction tx("Transform Entity", history);
                    history.record(std::make_unique<ChangeTransformCommand>(entity.uuid(), s_initial_transform, transform), context);
                }
                s_is_editing = false;
                s_editing_uuid = 0;
            }
        }, false);
    }

    void Inspector::draw_mesh_component(Entity entity, SystemContext& context) const {
        draw_component_header<MeshComponent>("Mesh", entity, [&](auto& mesh_comp) {
            draw_property_label("Mesh Asset");

            std::string current_label = "None / Select Mesh";
            if (mesh_comp.handle != 0) {
                const auto& meta = context.assets.metadata(mesh_comp.handle);
                if (meta.valid()) {
                    current_label = asset_display_name(meta);
                }
            }

            if (ImGui::BeginCombo("##MeshCombo", current_label.c_str())) {
                for (const auto& [handle, meta] : context.assets.registry()) {
                    if (meta.type != Asset::MESH) continue;
                    const bool is_selected = (mesh_comp.handle == handle);
                    const std::string item_name = asset_display_name(meta);

                    push_asset_id(handle);
                    if (ImGui::Selectable(item_name.c_str(), is_selected)) {
                        mesh_comp.handle = handle;
                    }
                    if (is_selected) ImGui::SetItemDefaultFocus();
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            draw_property_label("Asset UUID");
            ImGui::TextDisabled("%llu", static_cast<uint64_t>(mesh_comp.handle));
        });
    }

    void Inspector::draw_material_component(Entity entity, SystemContext& context) const {
        draw_component_header<MaterialComponent>("Material", entity, [&](auto& mat_comp) {
            draw_property_label("Material Asset");
            std::string current_label = "None (Mesh Default)";
            if (mat_comp.handle != 0) {
                const auto& meta = context.assets.metadata(mat_comp.handle);
                if (meta.valid()) {
                    current_label = asset_display_name(meta);
                }
            }

            if (ImGui::BeginCombo("##MaterialCombo", current_label.c_str())) {
                if (ImGui::Selectable("None (Mesh Default)", mat_comp.handle == 0)) {
                    mat_comp.handle = {0};
                }
                for (const auto& [handle, meta] : context.assets.registry()) {
                    if (meta.type != Asset::MATERIAL) continue;
                    const bool is_selected = (mat_comp.handle == handle);
                    const std::string item_name = asset_display_name(meta);

                    push_asset_id(handle);
                    if (ImGui::Selectable(item_name.c_str(), is_selected)) {
                        mat_comp.handle = handle;
                    }
                    if (is_selected) ImGui::SetItemDefaultFocus();
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_BROWSER_ITEM")) {
                    const AssetHandle dropped_handle = *static_cast<const AssetHandle*>(payload->Data);
                    const auto& meta = context.assets.metadata(dropped_handle);
                    if (meta.valid() && meta.type == Asset::MATERIAL) {
                        mat_comp.handle = dropped_handle;
                    }
                }
                ImGui::EndDragDropTarget();
            }

            const auto mat = context.assets.get<Material>(mat_comp.handle);
            if (!mat) return;

            const auto& mat_meta = context.assets.metadata(mat_comp.handle);
            const bool read_only = mat_meta.read_only;

            ImGui::BeginDisabled(read_only);

            draw_property_label("Base Color");
            ImGui::ColorEdit4("##BaseColor", glm::value_ptr(mat->base_color_factor));

            draw_property_label("Emissive");
            ImGui::ColorEdit3("##Emissive", glm::value_ptr(mat->emissive_factor),
                              ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);

            draw_property_label("Metallic");
            ImGui::SliderFloat("##Metallic", &mat->metallic_factor, 0.0f, 1.0f);

            draw_property_label("Roughness");
            ImGui::SliderFloat("##Roughness", &mat->roughness_factor, 0.0f, 1.0f);

            draw_property_label("Alpha Mode");
            static constexpr const char* kAlphaModes[] = {"Opaque", "Mask", "Blend"};
            int alpha_idx = static_cast<int>(mat->alpha_mode);
            if (ImGui::Combo("##AlphaMode", &alpha_idx, kAlphaModes, IM_ARRAYSIZE(kAlphaModes))) {
                mat->alpha_mode = static_cast<AlphaMode>(alpha_idx);
            }

            if (mat->alpha_mode == AlphaMode::Mask) {
                draw_property_label("Alpha Cutoff");
                ImGui::SliderFloat("##AlphaCutoff", &mat->alpha_cutoff, 0.0f, 1.0f);
            }

            draw_property_label("Double Sided");
            ImGui::Checkbox("##DoubleSided", &mat->double_sided);

            // Reusable texture slot helper (keeps handle + Texture2D pointer in sync)
            auto draw_texture_slot = [&](const char* label, const char* id,
                                         AssetHandle& tex_handle, std::shared_ptr<Texture2D>& tex_map) {
                draw_property_label(label);
                std::string tex_label = "None (Drag & Drop)";
                if (tex_handle != 0) {
                    const auto& meta = context.assets.metadata(tex_handle);
                    if (meta.valid()) tex_label = asset_display_name(meta);
                }

                if (ImGui::BeginCombo(id, tex_label.c_str())) {
                    if (ImGui::Selectable("None", tex_handle == 0)) {
                        tex_handle = {0};
                        tex_map.reset();
                    }
                    for (const auto& [handle, meta] : context.assets.registry()) {
                        if (meta.type != Asset::TEXTURE) continue;
                        const bool is_selected = (tex_handle == handle);

                        push_asset_id(handle);
                        if (ImGui::Selectable(asset_display_name(meta).c_str(), is_selected)) {
                            tex_handle = handle;
                            tex_map = context.assets.get<Texture2D>(handle);
                        }
                        if (is_selected) ImGui::SetItemDefaultFocus();
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }

                if (!read_only && ImGui::BeginDragDropTarget()) {
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_BROWSER_ITEM")) {
                        const AssetHandle dropped = *static_cast<const AssetHandle*>(payload->Data);
                        const auto& meta = context.assets.metadata(dropped);
                        if (meta.valid() && meta.type == Asset::TEXTURE) {
                            tex_handle = dropped;
                            tex_map = context.assets.get<Texture2D>(dropped);
                        }
                    }
                    ImGui::EndDragDropTarget();
                }
            };

            draw_texture_slot("Albedo Map", "##AlbedoTex", mat->albedo_handle, mat->albedo_map);
            draw_texture_slot("Normal Map", "##NormalTex", mat->normal_handle, mat->normal_map);
            draw_texture_slot("MR Map", "##MRTex", mat->metallic_roughness_handle, mat->metallic_roughness_map);
            draw_texture_slot("AO Map", "##AOTex", mat->ao_handle, mat->ao_map);
            draw_texture_slot("Emissive Map", "##EmissiveTex", mat->emissive_handle, mat->emissive_map);

            ImGui::EndDisabled();

            if (read_only) {
                draw_property_label("Asset File");
                if (ImGui::Button("Duplicate to Assets")) {
                    const std::string base_name = mat->name.empty() ? asset_display_name(mat_meta) : mat->name;
                    std::string candidate_name;
                    std::string v_path;
                    std::filesystem::path disk_path;

                    for (int suffix = 0;; ++suffix) {
                        candidate_name = (suffix == 0) ? base_name : (base_name + "_" + std::to_string(suffix));
                        v_path = "assets://materials/" + candidate_name + ".mat";
                        disk_path = context.assets.resolve_path(v_path);
                        if (disk_path.empty() || !std::filesystem::exists(disk_path)) {
                            break;
                        }
                    }

                    if (!disk_path.empty()) {
                        Material copy = *mat;
                        copy.name = candidate_name;
                        if (MaterialSerializer::save(disk_path, copy, context.assets)) {
                            if (const AssetHandle new_handle = context.assets.register_file(v_path, true); new_handle != 0) {
                                mat_comp.handle = new_handle;
                            }
                        }
                    }
                }
            }
            else if (!mat_meta.runtime_only && !mat_meta.filepath.empty()) {
                draw_property_label("Asset File");
                if (ImGui::Button("Save Material")) {
                    MaterialSerializer::save(mat_meta.filepath, *mat, context.assets);
                }
            }
        });
    }

    void Inspector::draw_lighting_components(Entity entity) const {
        draw_component_header<DirectionalLightComponent>("Directional Light", entity, [&](auto& light) {
            draw_property_label("Color");
            ImGui::ColorEdit3("##DirColor", glm::value_ptr(light.color));

            draw_property_label("Intensity");
            if (ImGui::DragFloat("##DirIntensity", &light.intensity, 0.05f, 0.0f, 100.0f, "%.2f")) {
                light.intensity = std::max(light.intensity, 0.0f);
            }

            draw_property_label("Cast Shadows");
            ImGui::Checkbox("##DirCastShadows", &light.cast_shadows);
        });

        draw_component_header<PointLightComponent>("Point Light", entity, [&](auto& light) {
            draw_property_label("Color");
            ImGui::ColorEdit3("##PointColor", glm::value_ptr(light.color));

            draw_property_label("Intensity");
            if (ImGui::DragFloat("##PointIntensity", &light.intensity, 0.1f, 0.0f, 1000.0f, "%.2f")) {
                light.intensity = std::max(light.intensity, 0.0f);
            }

            draw_property_label("Radius");
            if (ImGui::DragFloat("##PointRadius", &light.radius, 0.1f, 0.1f, 500.0f, "%.2f")) {
                light.radius = std::max(light.radius, 0.1f);
            }

            draw_property_label("Cast Shadows");
            ImGui::Checkbox("##PointCastShadows", &light.cast_shadows);
        });
    }

    void Inspector::draw_audio_source_component(Entity entity, SystemContext& context) const {
        draw_component_header<AudioSourceComponent>("Audio Source", entity, [&](auto& audio) {
            draw_property_label("Audio Asset");
            const auto& current_meta = context.assets.metadata(audio.sound_handle);
            std::string audio_label = current_meta.valid() ? asset_display_name(current_meta) : "None / Select Audio";

            if (ImGui::BeginCombo("##AudioCombo", audio_label.c_str())) {
                if (ImGui::Selectable("None", audio.sound_handle == 0)) {
                    audio.sound_handle = {0};
                    audio.filepath = "";
                }
                for (const auto& [handle, meta] : context.assets.registry()) {
                    if (meta.type != Asset::AUDIO) continue;
                    const bool is_selected = (audio.sound_handle == handle);
                    const std::string item_name = asset_display_name(meta);

                    push_asset_id(handle);
                    if (ImGui::Selectable(item_name.c_str(), is_selected)) {
                        audio.sound_handle = handle;
                        audio.filepath = meta.filepath.string();
                    }
                    if (is_selected) ImGui::SetItemDefaultFocus();
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            draw_property_label("Playback");
            {
                const bool has_audio = (audio.sound_handle != 0);
                const bool is_playing = context.audio.is_source_playing(audio);

                ImGui::BeginDisabled(!has_audio);

                if (is_playing) {
                    if (ImGui::Button("Pause##Audio", ImVec2(55.0f, 0.0f))) {
                        context.audio.pause_source(audio);
                    }
                }
                else {
                    if (ImGui::Button("Play##Audio", ImVec2(55.0f, 0.0f))) {
                        context.audio.play_source(context, audio);
                    }
                }

                ImGui::SameLine();
                if (ImGui::Button("Stop##Audio", ImVec2(55.0f, 0.0f))) {
                    context.audio.stop_source(audio);
                }

                ImGui::EndDisabled();
            }

            draw_property_label("Volume");
            ImGui::SliderFloat("##Volume", &audio.volume, 0.0f, 1.0f);

            draw_property_label("Pitch");
            ImGui::SliderFloat("##Pitch", &audio.pitch, 0.1f, 2.0f);

            draw_property_label("Loop");
            ImGui::Checkbox("##Loop", &audio.loop);

            draw_property_label("Spatial (3D)");
            ImGui::Checkbox("##Spatial", &audio.is_spatial);
        });
    }

    void Inspector::draw_rigid_body_component(Entity entity, SystemContext& context) const {
        draw_component_header<RigidBodyComponent>("Rigid Body", entity, [&](auto& rigid) {
            draw_property_label("Velocity");
            ImGui::SliderFloat3("##Velocity", &rigid.velocity.x, -10.0f, 10.0f, "%.2f");
        });
    }

    void Inspector::draw_add_component_button(Entity entity, SystemContext& context) const {
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - 150.0f) * 0.5f);
        if (ImGui::Button("+ Add Component", ImVec2(150.0f, 30.0f))) {
            ImGui::OpenPopup("AddComponentPopup");
        }

        if (ImGui::BeginPopup("AddComponentPopup")) {
            if (!entity.has_component<MaterialComponent>()) {
                if (ImGui::MenuItem("Material")) {
                    entity.add_component<MaterialComponent>();
                    ImGui::CloseCurrentPopup();
                }
            }
            // if (!entity.has_component<LODComponent>()) {
            //     if (ImGui::MenuItem("Level of Detail")) {
            //         entity.add_component<LODComponent>();
            //         ImGui::CloseCurrentPopup();
            //     }
            // }
            // if (!entity.has_component<BoxColliderComponent>()) {
            //     if (ImGui::MenuItem("Box Collider")) {
            //         auto& collider = entity.add_component<BoxColliderComponent>();
            //         if (entity.has_component<MeshComponent>()) {
            //             const auto& mesh_comp = entity.get_component<MeshComponent>();
            //             if (auto mesh = context.assets.get<Mesh>(mesh_comp.handle)) {
            //                 collider.size = mesh->local_bounds.max - mesh->local_bounds.min;
            //                 collider.center = (mesh->local_bounds.min + mesh->local_bounds.max) * 0.5f;
            //             }
            //         }
            //         ImGui::CloseCurrentPopup();
            //     }
            // }
            if (!entity.has_component<DirectionalLightComponent>()) {
                if (ImGui::MenuItem("Directional Light")) {
                    entity.add_component<DirectionalLightComponent>();
                    ImGui::CloseCurrentPopup();
                }
            }
            if (!entity.has_component<PointLightComponent>()) {
                if (ImGui::MenuItem("Point Light")) {
                    entity.add_component<PointLightComponent>();
                    ImGui::CloseCurrentPopup();
                }
            }
            if (!entity.has_component<AudioSourceComponent>()) {
                if (ImGui::MenuItem("Audio Source")) {
                    entity.add_component<AudioSourceComponent>();
                    ImGui::CloseCurrentPopup();
                }
            }
            if (!entity.has_component<RigidBodyComponent>()) {
                if (ImGui::MenuItem("Rigid Body")) {
                    entity.add_component<RigidBodyComponent>();
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndPopup();
        }
    }
}
