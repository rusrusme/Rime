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

void main() {
    vec4 world_pos = u_Model * vec4(a_Position, 1.0);
    v_WorldPos = world_pos.xyz;
    v_Normal = mat3(transpose(inverse(u_Model))) * a_Normal;
    v_UV = a_UV;

    gl_Position = u_ViewProjection * world_pos;
}

#frag
in vec3 v_WorldPos;
in vec3 v_Normal;
in vec2 v_UV;

uniform vec4 u_BaseColor = vec4(1.0);
uniform int u_HasAlbedoMap = 0;
layout(binding = 0) uniform sampler2D u_AlbedoMap;

uniform vec3 u_LightDir = normalize(vec3(0.4, 0.8, 0.6));
uniform vec3 u_LightColor = vec3(1.0);

out vec4 o_Color;

void main() {
    vec4 albedo = u_BaseColor;
    if (u_HasAlbedoMap != 0) {
        albedo *= texture(u_AlbedoMap, v_UV);
    }

    vec3 N = normalize(v_Normal);
    vec3 L = normalize(u_LightDir);
    vec3 V = camera_view_dir(v_WorldPos);
    vec3 H = normalize(L + V);

    float ndotl = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, H), 0.0), 32.0) * 0.25;

    vec3 ambient = 0.15 * albedo.rgb;
    vec3 lit = ambient + (albedo.rgb * ndotl + vec3(spec)) * u_LightColor;

    o_Color = vec4(lit, albedo.a);
}