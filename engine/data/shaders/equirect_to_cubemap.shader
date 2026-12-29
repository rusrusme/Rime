#version 460 core

#comp
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0) uniform sampler2D u_EquirectMap;
layout(rgba16f, binding = 0) writeonly uniform imageCube u_OutputCubemap;

const float INV_TWO_PI = 0.15915494309;
const float INV_PI     = 0.31830988618;

vec3 cubemap_direction(uint face, vec2 uv) {
    if (face == 0u) return normalize(vec3( 1.0, -uv.y, -uv.x)); // +X
    if (face == 1u) return normalize(vec3(-1.0, -uv.y,  uv.x)); // -X
    if (face == 2u) return normalize(vec3( uv.x,  1.0,  uv.y)); // +Y
    if (face == 3u) return normalize(vec3( uv.x, -1.0, -uv.y)); // -Y
    if (face == 4u) return normalize(vec3( uv.x, -uv.y,  1.0)); // +Z
    return                 normalize(vec3(-uv.x, -uv.y, -1.0)); // -Z
}

vec2 dir_to_equirect_uv(vec3 d) {
    float u = atan(d.z, d.x) * INV_TWO_PI + 0.5;
    float v = asin(clamp(d.y, -1.0, 1.0)) * INV_PI + 0.5;
    return vec2(u, v);
}

void main() {
    ivec3 gid  = ivec3(gl_GlobalInvocationID);
    ivec2 size = imageSize(u_OutputCubemap);
    if (gid.x >= size.x || gid.y >= size.y || gid.z >= 6) {
        return;
    }

    vec2 uv  = ((vec2(gid.xy) + 0.5) / vec2(size)) * 2.0 - 1.0;
    vec3 dir = cubemap_direction(uint(gid.z), uv);
    vec2 eq  = dir_to_equirect_uv(dir);

    vec3 color = clamp(textureLod(u_EquirectMap, eq, 0.0).rgb, vec3(0.0), vec3(65000.0));
    imageStore(u_OutputCubemap, gid, vec4(color, 1.0));
}