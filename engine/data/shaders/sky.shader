#version 460 core

#vert
uniform mat4 u_InvSkyViewProj;

out vec3 v_RayDir;

void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                    (gl_VertexID == 2) ? 3.0 : -1.0);
    v_RayDir    = (u_InvSkyViewProj * vec4(pos, 1.0, 1.0)).xyz;
    gl_Position = vec4(pos, 1.0, 1.0);
}

#frag
#include "common/lighting.glsl"
#include "common/environment.glsl"

in vec3 v_RayDir;
out vec4 o_Color;

void main() {
    vec3 dir     = normalize(v_RayDir);
    vec3 sun_dir = normalize(u_DirectionalLight.direction_intensity.xyz);
    vec3 color   = sample_sky_radiance(dir, sun_dir, u_DirectionalLight.color_pad.rgb, true);
    o_Color      = vec4(color, 1.0);
}