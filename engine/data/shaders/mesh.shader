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
    v_Tangent = vec4(normalize(mat3(u_Model) * a_Tangent.xyz), a_Tangent.w);
    v_UV = a_UV;

    gl_Position = u_ViewProjection * world_pos;
}

#frag
const float PI = 3.14159265359;

in vec3 v_WorldPos;
in vec3 v_Normal;
in vec2 v_UV;
in vec4 v_Tangent;

// Material uniforms (matches engine::Material / glTF 2.0)
uniform vec4  u_BaseColor = vec4(1.0);
uniform float u_MetallicFactor = 0.0;
uniform float u_RoughnessFactor = 1.0;

uniform int u_HasAlbedoMap = 0;
uniform int u_HasNormalMap = 0;
uniform int u_HasMetallicRoughnessMap = 0;

layout(binding = 0) uniform sampler2D u_AlbedoMap;
layout(binding = 1) uniform sampler2D u_NormalMap;
layout(binding = 2) uniform sampler2D u_MetallicRoughnessMap;

// Simple directional light (can later be moved to a Light UBO in common/)
uniform vec3  u_LightDir = normalize(vec3(0.4, 0.8, 0.6));
uniform vec3  u_LightColor = vec3(1.0);
uniform float u_LightIntensity = 2.5;
uniform float u_AmbientStrength = 0.12;

out vec4 o_Color;

vec3 compute_normal() {
    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) {
        N = -N;
    }

    if (u_HasNormalMap == 0) {
        return N;
    }

    // Gram-Schmidt orthogonalization for TBN
    vec3 T = normalize(v_Tangent.xyz - dot(v_Tangent.xyz, N) * N);
    vec3 B = cross(N, T) * v_Tangent.w;
    mat3 TBN = mat3(T, B, N);

    vec3 tangent_normal = texture(u_NormalMap, v_UV).xyz * 2.0 - 1.0;
    return normalize(TBN * tangent_normal);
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

void main() {
    // Albedo (albedo_map is loaded as SRGBA8, so hardware decodes it to linear)
    vec4 base_color = u_BaseColor;
    if (u_HasAlbedoMap != 0) {
        base_color *= texture(u_AlbedoMap, v_UV);
    }

    // glTF packs roughness in G and metallic in B
    float roughness = u_RoughnessFactor;
    float metallic  = u_MetallicFactor;
    if (u_HasMetallicRoughnessMap != 0) {
        vec4 mr = texture(u_MetallicRoughnessMap, v_UV);
        roughness *= mr.g;
        metallic  *= mr.b;
    }
    roughness = clamp(roughness, 0.04, 1.0);
    metallic  = clamp(metallic, 0.0, 1.0);

    vec3 N = compute_normal();
    vec3 V = camera_view_dir(v_WorldPos);
    vec3 L = normalize(u_LightDir);
    vec3 H = normalize(V + L);

    float ndotl = max(dot(N, L), 0.0);
    float ndotv = max(dot(N, V), 1e-4);
    float ndoth = max(dot(N, H), 0.0);
    float hdotv = max(dot(H, V), 0.0);

    vec3 f0 = mix(vec3(0.04), base_color.rgb, metallic);
    vec3 F  = fresnel_schlick(hdotv, f0);
    float D = distribution_ggx(ndoth, roughness);
    float G = geometry_smith(ndotv, ndotl, roughness);

    vec3 specular = (D * G * F) / max(4.0 * ndotv * ndotl, 1e-4);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 diffuse = kD * base_color.rgb / PI;

    vec3 radiance = u_LightColor * u_LightIntensity;
    vec3 direct = (diffuse + specular) * radiance * ndotl;
    vec3 ambient = base_color.rgb * u_AmbientStrength;

    vec3 color = ambient + direct;
    o_Color = vec4(color, base_color.a);
}