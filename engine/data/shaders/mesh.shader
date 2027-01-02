#version 460 core

#common
#include "common/camera.glsl"

#vert
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Tangent;

uniform mat4 u_Model;

out vec3 v_WorldPos;
out vec3 v_Normal;
out vec2 v_UV;
out vec4 v_Tangent;

void main() {
    vec4 world_pos = u_Model * vec4(a_Position, 1.0);
    v_WorldPos = world_pos.xyz;

    mat3 normal_matrix = mat3(transpose(inverse(u_Model)));
    v_Normal = normalize(normal_matrix * a_Normal);
    v_Tangent = vec4(mat3(u_Model) * a_Tangent.xyz, a_Tangent.w);
    v_UV = a_UV;

    gl_Position = u_ViewProjection * world_pos;
}

#frag
#include "common/material.glsl"
#include "common/lighting.glsl"
#include "common/shadows.glsl"
#include "common/environment.glsl"

const float PI = 3.14159265359;

in vec3 v_WorldPos;
in vec3 v_Normal;
in vec2 v_UV;
in vec4 v_Tangent;

out vec4 o_Color;

vec3 compute_normal() {
    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) {
        N = -N;
    }

    if (u_NormalScale <= 0.0) {
        return N;
    }

    vec3 t_ortho = v_Tangent.xyz - dot(v_Tangent.xyz, N) * N;
    if (dot(t_ortho, t_ortho) < 1e-8) {
        return N;
    }

    vec3 T = normalize(t_ortho);
    vec3 B = cross(N, T) * v_Tangent.w;
    mat3 TBN = mat3(T, B, N);

    vec3 tangent_normal = texture(u_NormalMap, v_UV).xyz * 2.0 - 1.0;
    tangent_normal.xy *= u_NormalScale;
    return normalize(TBN * normalize(tangent_normal));
}

float distribution_ggx(float ndoth, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float denom = (ndoth * ndoth) * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denom * denom, 1e-6);
}

float geometry_schlick_ggx(float ndotv, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return ndotv / max(ndotv * (1.0 - k) + k, 1e-6);
}

float geometry_smith(float ndotv, float ndotl, float roughness) {
    return geometry_schlick_ggx(ndotv, roughness) * geometry_schlick_ggx(ndotl, roughness);
}

vec3 fresnel_schlick(float cos_theta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

vec3 evaluate_pbr(vec3 N, vec3 V, vec3 L, vec3 albedo, float metallic, float roughness, vec3 f0) {
    float ndotl = max(dot(N, L), 0.0);
    if (ndotl <= 0.0) {
        return vec3(0.0);
    }

    vec3 H = normalize(V + L);
    float ndotv = max(dot(N, V), 1e-4);
    float ndoth = max(dot(N, H), 0.0);
    float hdotv = max(dot(H, V), 0.0);

    vec3 F  = fresnel_schlick(hdotv, f0);
    float D = distribution_ggx(ndoth, roughness);
    float G = geometry_smith(ndotv, ndotl, roughness);

    vec3 specular = (D * G * F) / max(4.0 * ndotv * ndotl, 1e-4);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 diffuse = kD * albedo / PI;

    return (diffuse + specular) * ndotl;
}

void main() {
    vec4 base_color = u_BaseColor * texture(u_AlbedoMap, v_UV);
    if (base_color.a < u_AlphaCutoff) {
        discard;
    }

    vec4 mr = texture(u_MetallicRoughnessMap, v_UV);
    float roughness = clamp(u_RoughnessFactor * mr.g, 0.04, 1.0);
    float metallic  = clamp(u_MetallicFactor * mr.b, 0.0, 1.0);

    float ao      = mix(1.0, texture(u_AOMap, v_UV).r, u_AOStrength);
    vec3 emissive = texture(u_EmissiveMap, v_UV).rgb * u_EmissiveFactor.rgb;

    vec3 N  = compute_normal();
    vec3 V  = camera_view_dir(v_WorldPos);
    vec3 f0 = mix(vec3(0.04), base_color.rgb, metallic);

    // Directional light + CSM shadow visibility
    vec3 dir_L        = normalize(u_DirectionalLight.direction_intensity.xyz);
    vec3 dir_radiance = u_DirectionalLight.color_pad.rgb * u_DirectionalLight.direction_intensity.w;
    float view_depth  = -(u_View * vec4(v_WorldPos, 1.0)).z;
    float shadow      = calculate_directional_shadow(v_WorldPos, view_depth, N, dir_L);
    vec3 direct       = evaluate_pbr(N, V, dir_L, base_color.rgb, metallic, roughness, f0) * dir_radiance * shadow;

    // Point lights (smooth windowed inverse-square attenuation + omnidirectional shadows)
    uint count = min(u_PointLightCount, MAX_POINT_LIGHTS);
    for (uint i = 0u; i < count; ++i) {
        vec3 light_pos = u_PointLights[i].position_radius.xyz;
        vec3 to_light  = light_pos - v_WorldPos;
        float dist     = length(to_light);
        float radius   = max(u_PointLights[i].position_radius.w, 1e-4);

        if (dist < radius) {
            vec3 L            = to_light / max(dist, 1e-4);
            float ratio       = dist / radius;
            float falloff     = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
            float attenuation = (falloff * falloff) / (dist * dist + 1.0);
            vec3 radiance     = u_PointLights[i].color_intensity.rgb * u_PointLights[i].color_intensity.w * attenuation;
            float p_shadow    = calculate_point_shadow(i, light_pos, v_WorldPos, N, L);

            direct += evaluate_pbr(N, V, L, base_color.rgb, metallic, roughness, f0) * radiance * p_shadow;
        }
    }

    vec3 ambient = evaluate_environment_ambient(
        N, V, base_color.rgb, metallic, roughness, f0,
        dir_L, u_DirectionalLight.color_pad.rgb, ao, u_Ambient
    );
    vec3 color = ambient + direct + emissive;
    color      = apply_distance_fog(color, v_WorldPos, camera_position(), dir_L, u_DirectionalLight.color_pad.rgb);

    if (u_ShadowParams.w > 0.5) {
        color = mix(color, color * shadow_cascade_debug_tint(view_depth), 0.45);
    }
    o_Color = vec4(color, base_color.a);
}