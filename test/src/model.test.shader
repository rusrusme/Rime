uniform mat4 u_ViewProj;
uniform mat4 u_Model;

#vert
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Tangent;

out vec3 v_WorldPos;
out vec2 v_UV;
out mat3 v_TBN;

void main() {
    vec4 world_pos = u_Model * vec4(a_Position, 1.0);
    v_WorldPos = world_pos.xyz;
    v_UV = a_UV;

    mat3 normal_mat = mat3(transpose(inverse(u_Model)));
    vec3 N = normalize(normal_mat * a_Normal);
    vec3 T = normal_mat * a_Tangent.xyz;
    T = length(T) > 0.0001 ? normalize(T - dot(T, N) * N) : vec3(1.0, 0.0, 0.0);
    float handedness = a_Tangent.w == 0.0 ? 1.0 : a_Tangent.w;
    vec3 B = cross(N, T) * handedness;
    v_TBN = mat3(T, B, N);

    gl_Position = u_ViewProj * world_pos;
}

#frag
layout(binding = 0) uniform sampler2D u_Albedo;
layout(binding = 1) uniform sampler2D u_NormalMap;
layout(binding = 2) uniform sampler2D u_MetallicRoughness;

uniform vec4 u_BaseColor;
uniform vec3 u_CameraPos;
uniform float u_Metallic;
uniform float u_Roughness;

in vec3 v_WorldPos;
in vec2 v_UV;
in mat3 v_TBN;

out vec4 o_Color;

void main() {
    vec4 albedo_sample = texture(u_Albedo, v_UV) * u_BaseColor;
    vec3 albedo = albedo_sample.rgb;

    vec3 tangent_n = texture(u_NormalMap, v_UV).xyz * 2.0 - 1.0;
    vec3 N = normalize(v_TBN * tangent_n);

    vec2 mr = texture(u_MetallicRoughness, v_UV).gb;
    float roughness = clamp(mr.x * u_Roughness, 0.04, 1.0);
    float metallic = clamp(mr.y * u_Metallic, 0.0, 1.0);

    vec3 V = normalize(u_CameraPos - v_WorldPos);
    vec3 L = normalize(vec3(0.6, 1.0, 0.8));
    vec3 H = normalize(L + V);

    float ndotl = max(dot(N, L), 0.0);
    float shininess = mix(128.0, 4.0, roughness * roughness);
    float spec_strength = pow(max(dot(N, H), 0.0), shininess) * (1.0 - roughness * 0.85);

    vec3 diffuse_color = albedo * (1.0 - metallic);
    vec3 spec_tint = mix(vec3(0.04), albedo, metallic);

    vec3 ambient = mix(vec3(0.08, 0.09, 0.11), vec3(0.18, 0.20, 0.24), N.y * 0.5 + 0.5) * albedo;
    vec3 color = ambient + (diffuse_color * ndotl + spec_tint * spec_strength * ndotl) * 1.4;

    // Linear -> sRGB for RGBA8 framebuffer output
    color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    o_Color = vec4(color, albedo_sample.a);
}