//
// Copyright (c) 2026 rusrusme
// All rights reserved.
//

#include "ShaderPreprocessor.hpp"

#include <algorithm>
#include <fstream>
#include <unordered_set>

namespace engine {
    namespace {
        enum class ParseSection : uint8_t {
            Common,
            Vertex,
            Fragment,
            Geometry,
            Compute
        };

        struct PreprocessState {
            std::vector<std::filesystem::path> include_roots;
            std::string version_line = "#version 460 core";

            ParseSection active_section = ParseSection::Common;
            std::string common_source;
            std::unordered_map<ShaderStage, std::string> stage_sources;

            std::vector<std::filesystem::path> included_files;
            std::unordered_map<std::string, uint32_t> file_ids;

            std::unordered_set<std::string> common_pragma_once;
            std::unordered_set<std::string> active_pragma_once;
            std::vector<std::string> include_stack;

            std::string& current_buffer() {
                switch (active_section) {
                    case ParseSection::Common: return common_source;
                    case ParseSection::Vertex: return stage_sources[ShaderStage::Vertex];
                    case ParseSection::Fragment: return stage_sources[ShaderStage::Fragment];
                    case ParseSection::Geometry: return stage_sources[ShaderStage::Geometry];
                    case ParseSection::Compute: return stage_sources[ShaderStage::Compute];
                }
                return common_source;
            }

            uint32_t register_file(const std::filesystem::path& path, const std::string& key) {
                if (const auto it = file_ids.find(key); it != file_ids.end()) {
                    return it->second;
                }
                const auto id = static_cast<uint32_t>(included_files.size());
                included_files.push_back(path);
                file_ids.emplace(key, id);
                return id;
            }
        };

        std::string_view trim(std::string_view sv) {
            while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) {
                sv.remove_prefix(1);
            }
            while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) {
                sv.remove_suffix(1);
            }
            return sv;
        }

        std::string strip_line_comments(const std::string_view line, bool& in_block_comment) {
            std::string out;
            out.reserve(line.size());

            for (size_t i = 0; i < line.size(); ++i) {
                if (in_block_comment) {
                    if (line[i] == '*' && i + 1 < line.size() && line[i + 1] == '/') {
                        in_block_comment = false;
                        ++i;
                    }
                    continue;
                }

                if (line[i] == '/' && i + 1 < line.size()) {
                    if (line[i + 1] == '/') {
                        break;
                    }
                    if (line[i + 1] == '*') {
                        in_block_comment = true;
                        ++i;
                        continue;
                    }
                }
                out.push_back(line[i]);
            }
            return out;
        }

        std::filesystem::path normalize_path(const std::filesystem::path& p) {
            if (p.empty()) return {};
            std::error_code ec;
            auto canonical = std::filesystem::weakly_canonical(p, ec);
            return ec ? p.lexically_normal() : canonical;
        }

        std::expected<std::string, std::string> read_text_file(const std::filesystem::path& path) {
            std::ifstream file(path, std::ios::binary);
            if (!file.is_open()) {
                return std::unexpected("Failed to open shader file: " + path.string());
            }
            return std::string(std::istreambuf_iterator<char>(file), {});
        }

        std::expected<std::filesystem::path, std::string> resolve_include(
            const std::string_view include_name,
            const std::filesystem::path& current_dir,
            const std::span<const std::filesystem::path> include_roots) {
            if (!current_dir.empty()) {
                const auto local_candidate = current_dir / include_name;
                if (std::filesystem::exists(local_candidate)) {
                    return normalize_path(local_candidate);
                }
            }

            for (const auto& root : include_roots) {
                if (root.empty()) continue;
                const auto root_candidate = root / include_name;
                if (std::filesystem::exists(root_candidate)) {
                    return normalize_path(root_candidate);
                }
            }

            return std::unexpected("Could not find #include \"" + std::string(include_name) + "\"");
        }

        std::expected<void, std::string> process_source(
            const std::string_view source,
            const std::filesystem::path& current_path,
            PreprocessState& state,
            const bool is_root) {
            const std::filesystem::path normalized = normalize_path(current_path);
            const std::string key                  = normalized.empty() ? "<memory>" : normalized.generic_string();

            if (state.active_pragma_once.contains(key)) {
                return {};
            }

            if (std::ranges::find(state.include_stack, key) != state.include_stack.end()) {
                return std::unexpected("Circular #include detected: " + key);
            }

            const uint32_t file_id = state.register_file(normalized.empty() ? std::filesystem::path("<memory>") : normalized, key);
            state.include_stack.push_back(key);

            if (!is_root) {
                state.current_buffer() += "#line 1 " + std::to_string(file_id) + "\n";
            }

            bool in_block_comment = false;
            uint32_t line_number  = 0;
            size_t pos            = 0;

            while (pos <= source.size()) {
                const size_t nl       = source.find('\n', pos);
                std::string_view line = nl == std::string_view::npos
                                            ? source.substr(pos)
                                            : source.substr(pos, nl - pos);
                pos = nl == std::string_view::npos ? source.size() + 1 : nl + 1;

                if (!line.empty() && line.back() == '\r') {
                    line.remove_suffix(1);
                }

                ++line_number;

                const std::string cleaned        = strip_line_comments(line, in_block_comment);
                const std::string_view directive = trim(cleaned);

                if (directive.starts_with('#')) {
                    if (directive == "#pragma once") {
                        state.active_pragma_once.insert(key);
                        if (state.active_section == ParseSection::Common) {
                            state.common_pragma_once.insert(key);
                        }
                        state.current_buffer().push_back('\n');
                        continue;
                    }

                    if (directive.starts_with("#version")) {
                        state.version_line = std::string(directive);
                        state.current_buffer().push_back('\n');
                        continue;
                    }

                    if (directive == "#common") {
                        if (!is_root) {
                            return std::unexpected("#common is not allowed inside included file: " + key);
                        }
                        state.active_section     = ParseSection::Common;
                        state.active_pragma_once = state.common_pragma_once;
                        state.common_source      += "#line " + std::to_string(line_number + 1) + " " + std::to_string(file_id) + "\n";
                        continue;
                    }

                    auto switch_stage = [&](const ParseSection section, const ShaderStage stage) -> std::expected<void, std::string> {
                        if (!is_root) {
                            return std::unexpected("Stage marker is not allowed inside included file: " + key);
                        }
                        if (state.stage_sources.contains(stage)) {
                            return std::unexpected("Duplicate shader stage in " + key);
                        }
                        state.active_section       = section;
                        state.active_pragma_once   = state.common_pragma_once;
                        state.stage_sources[stage] += "#line " + std::to_string(line_number + 1) + " " + std::to_string(file_id) + "\n";
                        return {};
                    };

                    if (directive == "#vert") {
                        if (auto res = switch_stage(ParseSection::Vertex, ShaderStage::Vertex); !res) return res;
                        continue;
                    }
                    if (directive == "#frag") {
                        if (auto res = switch_stage(ParseSection::Fragment, ShaderStage::Fragment); !res) return res;
                        continue;
                    }
                    if (directive == "#geom") {
                        if (auto res = switch_stage(ParseSection::Geometry, ShaderStage::Geometry); !res) return res;
                        continue;
                    }
                    if (directive == "#comp") {
                        if (auto res = switch_stage(ParseSection::Compute, ShaderStage::Compute); !res) return res;
                        continue;
                    }

                    if (directive.starts_with("#include")) {
                        const size_t first_quote = directive.find('"');
                        const size_t last_quote  = first_quote != std::string_view::npos
                                                      ? directive.find('"', first_quote + 1)
                                                      : std::string_view::npos;
                        if (first_quote == std::string_view::npos || last_quote == std::string_view::npos || last_quote <= first_quote + 1) {
                            return std::unexpected(key + ":" + std::to_string(line_number) + ": malformed #include directive");
                        }

                        const std::string_view include_name = directive.substr(first_quote + 1, last_quote - first_quote - 1);
                        auto resolved                       = resolve_include(include_name, normalized.parent_path(), state.include_roots);
                        if (!resolved) {
                            return std::unexpected(key + ":" + std::to_string(line_number) + ": " + resolved.error());
                        }

                        auto included_source = read_text_file(*resolved);
                        if (!included_source) {
                            return std::unexpected(included_source.error());
                        }

                        if (auto res = process_source(*included_source, *resolved, state, false); !res) {
                            return res;
                        }

                        state.current_buffer() += "#line " + std::to_string(line_number + 1) + " " + std::to_string(file_id) + "\n";
                        continue;
                    }
                }

                state.current_buffer() += line;
                state.current_buffer().push_back('\n');
            }

            state.include_stack.pop_back();
            return {};
        }

        std::expected<PreprocessedShader, std::string> finalize(
            PreprocessState& state,
            const std::filesystem::path& label,
            const std::span<const ShaderDefine> defines) {
            if (state.stage_sources.empty()) {
                return std::unexpected("Shader contains no stage markers (#vert, #frag, #geom, #comp): " + label.string());
            }

            std::string defines_block;
            for (const auto& def : defines) {
                if (def.name.empty()) continue;
                defines_block += "#define ";
                defines_block += def.name;
                if (!def.value.empty()) {
                    defines_block += ' ';
                    defines_block += def.value;
                }
                defines_block += '\n';
            }

            PreprocessedShader result;
            result.included_files = std::move(state.included_files);

            for (auto& [stage, stage_body] : state.stage_sources) {
                std::string full_source;
                full_source.reserve(
                                    state.version_line.size() + defines_block.size() + state.common_source.size() + stage_body.size() + 32
                                   );
                full_source += state.version_line;
                full_source += '\n';
                full_source += defines_block;
                full_source += "#line 1 0\n";
                full_source += state.common_source;
                full_source += stage_body;
                result.stages.emplace(stage, std::move(full_source));
            }

            return result;
        }
    }

    std::expected<PreprocessedShader, std::string> ShaderPreprocessor::preprocess_file(
        const std::filesystem::path& filepath,
        const std::span<const std::filesystem::path> include_roots,
        const std::span<const ShaderDefine> defines) {
        const auto normalized = normalize_path(filepath);
        auto source           = read_text_file(normalized);
        if (!source) {
            return std::unexpected(source.error());
        }

        PreprocessState state;
        state.include_roots.reserve(include_roots.size());
        for (const auto& root : include_roots) {
            if (!root.empty()) {
                state.include_roots.push_back(normalize_path(root));
            }
        }

        if (auto res = process_source(*source, normalized, state, true); !res) {
            return std::unexpected(res.error());
        }

        return finalize(state, normalized, defines);
    }

    std::expected<PreprocessedShader, std::string> ShaderPreprocessor::preprocess_source(
        const std::string_view source,
        const std::filesystem::path& virtual_path,
        const std::span<const std::filesystem::path> include_roots,
        const std::span<const ShaderDefine> defines) {
        PreprocessState state;
        state.include_roots.reserve(include_roots.size());
        for (const auto& root : include_roots) {
            if (!root.empty()) {
                state.include_roots.push_back(normalize_path(root));
            }
        }

        if (auto res = process_source(source, virtual_path, state, true); !res) {
            return std::unexpected(res.error());
        }

        return finalize(state, virtual_path.empty() ? std::filesystem::path("<memory>") : virtual_path, defines);
    }
}
